"""Local Hex board. Run with make gui, or python3 gui/server.py for a URL only."""

import argparse
import json
import select
import subprocess
import threading
import webbrowser
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from tempfile import TemporaryDirectory

GUI = Path(__file__).resolve().parent
ROOT = GUI.parent
CACHE = ROOT / ".cache" / "gui"
SOURCES = [GUI / "engine.cpp", ROOT / "src/search/search.cpp"]
ASSETS = {"/": "index.html", "/style.css": "style.css", "/app.js": "app.js",
          "/board.js": "board.js", "/bee.svg": "bee.svg"}
TYPES = {".html": "text/html", ".css": "text/css", ".js": "text/javascript", ".svg": "image/svg+xml"}
engine_lock = threading.Lock()


def engine_for(size):
    binary = CACHE / f"abeille-{size}"
    sources = [*SOURCES, *ROOT.glob("src/**/*.h")]
    if binary.exists() and binary.stat().st_mtime >= max(p.stat().st_mtime for p in sources):
        return binary

    CACHE.mkdir(parents=True, exist_ok=True)
    print(f"Building Abeille for {size} × {size}…", flush=True)
    with TemporaryDirectory(dir=CACHE) as tmp:
        output = Path(tmp) / "engine"
        subprocess.run(["g++", "-O3", "-std=c++20", f"-DHEX_BOARD_SIZE={size}",
                        *SOURCES, "-o", output], check=True, timeout=90)
        output.replace(binary)
    return binary


def analyze(data, connection):
    size, ms, moves = data["size"], data["ms"], data["moves"]
    if (type(size) is not int or not 2 <= size <= 26 or
            type(ms) is not int or not 100 <= ms <= 5000 or
            not isinstance(moves, list) or len(moves) >= size * size or
            any(type(p) is not int or not 0 <= p < size * size for p in moves) or
            len(set(moves)) != len(moves)):
        raise ValueError("Invalid position or settings")

    # Bound memory even when several tabs request analysis at once.
    with engine_lock:
        if select.select([connection], [], [], 0)[0]:
            return None
        engine = engine_for(size)
        command = [engine, str(ms), *map(str, moves)]
        with subprocess.Popen(command, stdout=subprocess.PIPE) as process:
            # The engine writes once at the end. A closed HTTP connection cancels the search.
            ready, _, _ = select.select([connection, process.stdout], [], [], ms / 1000 + 5)
            if process.stdout not in ready:
                process.kill()
                if not ready:
                    raise TimeoutError("Search timed out")
                return None
            result, _ = process.communicate()
            if process.returncode:
                raise subprocess.CalledProcessError(process.returncode, command)
            return result


class Handler(BaseHTTPRequestHandler):
    def reply(self, body, mime="application/json", status=200):
        self.send_response(status)
        self.send_header("Content-Type", mime + "; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Frame-Options", "DENY")
        self.end_headers()
        try:
            self.wfile.write(body)
        except (BrokenPipeError, ConnectionResetError):
            pass  # The player changed the position during search.

    def do_GET(self):
        if self.path not in ASSETS:
            return self.send_error(404)
        path = GUI / ASSETS[self.path]
        self.reply(path.read_bytes(), TYPES[path.suffix])

    def do_POST(self):
        if self.path != "/api/search":
            return self.send_error(404)
        host = self.headers.get("Host", "")
        if (host not in (f"127.0.0.1:{self.server.server_port}", f"localhost:{self.server.server_port}")
                or self.headers.get("Origin", f"http://{host}") != f"http://{host}"
                or self.headers.get_content_type() != "application/json"):
            return self.send_error(403)
        try:
            length = int(self.headers.get("Content-Length", 0))
            if not 0 < length <= 8192:
                return self.send_error(400)
            result = analyze(json.loads(self.rfile.read(length)), self.connection)
        except (ValueError, KeyError, TypeError):
            return self.send_error(400)
        except (subprocess.SubprocessError, OSError) as exc:
            print(exc, flush=True)
            return self.send_error(500)
        if result is not None:
            self.reply(result)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int, default=8765)
    parser.add_argument("--open", action="store_true", help="open the game in your browser")
    args = parser.parse_args()
    with ThreadingHTTPServer(("127.0.0.1", args.port), Handler) as server:
        url = f"http://127.0.0.1:{server.server_port}"
        print(f"Abeille is running at {url}  ·  Press Ctrl+C to stop", flush=True)
        if args.open:
            webbrowser.open(url)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass
