import subprocess
import math
import sys
import concurrent.futures
import threading
import re
import tempfile
from contextlib import closing

# We need a lock to prevent parallel threads from printing over each other
print_lock = threading.Lock()

class GTPEngine:
    def __init__(self, binary_path, name):
        self.name = name
        self.stderr = tempfile.TemporaryFile(mode="w+")
        self.process = subprocess.Popen(
            [binary_path],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=self.stderr,
            text=True,
            bufsize=0
        )

    def send(self, cmd):
        try:
            self.process.stdin.write(cmd + "\n")
        except BrokenPipeError:
            # Read EOF below to report the engine's startup error.
            pass
        
        response = ""
        while True:
            line = self.process.stdout.readline()
            if line == "\n": 
                break
            if line == "":
                self.stderr.seek(0)
                raise RuntimeError(f"{self.name} died after {cmd}\n{self.stderr.read()}")
            response += line

        if not response.startswith("="):
            raise RuntimeError(f"{self.name} failed {cmd}: {response.strip()}")
        result = response[1:].strip()
        if cmd.startswith("genmove "):
            # Some builds print search statistics before the move.
            result = result.rsplit("\n", 1)[-1].strip().lower()
            if not re.fullmatch(r"resign|[a-m](?:[1-9]|1[0-3])", result):
                raise RuntimeError(f"{self.name} returned an invalid move: {result!r}")
        return result

    def close(self):
        try:
            self.process.communicate("quit\n", timeout=1)
        except subprocess.TimeoutExpired:
            self.process.kill()
            self.process.communicate()
        finally:
            self.stderr.close()

def calculate_elo(wins, losses):
    total = wins + losses
    if total == 0: return 0.0
    win_rate = wins / total
    
    if win_rate == 1.0: return 800.0
    if win_rate == 0.0: return -800.0
    
    return -400.0 * math.log10(1.0 / win_rate - 1.0)

def play_game(engine_black, engine_white, timelimit, nodes, verbose=False):
    for engine in (engine_black, engine_white):
        engine.send(f"setoption nodes {nodes}")
        # Allocate the search tree before the first timed move.
        engine.send("setoption time 0")
        engine.send("genmove black")
        engine.send("clear_board")
        # SearchLimits stops when elapsed whole milliseconds exceed the limit.
        engine.send(f"setoption time {timelimit - 1}")

    while True:
        # Black's Turn
        b_move = engine_black.send("genmove black")
        if b_move == "resign":
            return 2 # Player 2 (White) wins

        engine_white.send(f"play black {b_move}")

        if verbose:
            print(b_move)

        # White's Turn
        w_move = engine_white.send("genmove white")
        if w_move == "resign":
            return 1 # Player 1 (Black) wins

        engine_black.send(f"play white {w_move}")

        if verbose:
            print(w_move)

def play_single_match(bin_a, bin_b, timelimit, nodes, game_index, verbose=False):
    """Worker function that spins up fresh engines for one single game."""
    with closing(GTPEngine(bin_a, "Engine A")) as engine_a, closing(GTPEngine(bin_b, "Engine B")) as engine_b:
        if game_index % 2 == 0:
            return play_game(engine_a, engine_b, timelimit, nodes, verbose) == 1
        return play_game(engine_b, engine_a, timelimit, nodes, verbose) == 2

def run_tournament(bin_a, bin_b, games, timelimit, nodes, concurrency):
    wins_a = 0
    wins_b = 0

    print(f"Starting tournament: {games} games, {concurrency} at a time.")

    # Create a pool of worker threads
    with concurrent.futures.ThreadPoolExecutor(max_workers=concurrency) as executor:
        # Submit all the games to the pool
        futures = [
            executor.submit(play_single_match, bin_a, bin_b, timelimit, nodes, i) 
            for i in range(games)
        ]
        
        # As each game finishes, tally the score and print safely
        for future in concurrent.futures.as_completed(futures):
            a_won = future.result()
            
            if a_won:
                wins_a += 1
            else:
                wins_b += 1
                
            with print_lock:
                print(f"Score so far: Engine A [{wins_a} - {wins_b}] Engine B")

    elo_diff = calculate_elo(wins_a, wins_b)
    
    print("\n" + "="*30)
    print("TOURNAMENT COMPLETE")
    print(f"Engine A Wins: {wins_a}")
    print(f"Engine B Wins: {wins_b}")
    print(f"Elo Difference for A: {elo_diff:+.2f} Elo")
    print("="*30)

if __name__ == "__main__":
    # Example usage: python3 arena.py ./hex_old ./hex_new 100 15 200000 8
    if len(sys.argv) != 7:
        print("Usage: python3 arena.py <binary1> <binary2> <games> <milliseconds_per_move> <nodes> <threads>")
        sys.exit(1)

    bin_a = sys.argv[1]
    bin_b = sys.argv[2]
    games = int(sys.argv[3])
    timelimit = int(sys.argv[4])
    nodes = int(sys.argv[5])
    concurrency = int(sys.argv[6])

    if timelimit < 1:
        sys.exit("Time per move must be at least 1 ms.")
    # Expansion requires root + legal moves to fit strictly below the node limit.
    if nodes <= 1 + 13 * 13:
        sys.exit("Use at least 171 nodes for 13x13 Hex.")

    if concurrency == 0:
        play_single_match(bin_a, bin_b, timelimit, nodes, 0, True)
    else:
        run_tournament(bin_a, bin_b, games, timelimit, nodes, concurrency)