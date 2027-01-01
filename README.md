# Abeille

Abeille is a Hex engine built to explore Monte Carlo tree search (MCTS).

## Play in your browser

Start the GUI from the project directory.

```sh
make gui
```

If the browser doesn’t open automatically, open the URL printed in the terminal.
Choose **New game** to set the board size, time per move, and which side you play.
Press `Ctrl+C` in the terminal to stop the server.

The GUI needs Python 3 and `g++` with C++20 support. It builds the engine on demand.

## Command-line engine

```sh
make
./hex-1.10
```

The default board is 13×13. To build for a different size, pass `BOARD_SIZE` to `make`, for example `make BOARD_SIZE=11`.

Type `list_commands` at the engine prompt to see the available commands. For example, `setoption time 500` sets the move time limit to 500 ms, and `setoption nodes 1000000` caps the search tree at one million nodes.

## Search

The engine uses PUCT and RAVE to guide tree search. It checks virtual connections for winning moves and forced replies. During playouts it tries bridge replies and learned countermoves before picking a random move.

The command-line engine uses a bundled neural policy on boards up to 19×19. Pass `--uniform` to use uniform move priors or give the engine a path to a compatible `.nn` file to load different weights. The browser GUI uses uniform move priors.
