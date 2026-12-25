# VibeChess

A pure classical C++20 UCI chess engine built from scratch with bitboards, lockless Lazy SMP, and alpha-beta search. No neural networks or external engine dependencies.

## Architecture

### Board Representation & Move Generation
* **Precomputed Magic Bitboards:** `O(1)` sliding piece attack lookups using embedded, collision-verified 64-bit magic constants (`src/magic.cpp`).
* **Incremental Zobrist Hashing:** Rolling 64-bit hash updated on every `make_move` and `make_null_move` (`src/board.cpp`).
* **Stack-Allocated Move Lists:** Fixed-size `MoveGen::MoveList` with a captures/promotions-only mode for quiescence search (`src/movegen.h`).
* **Strict FEN Validation:** Rejects malformed/short FENs, strips impossible castling rights when rooks are absent, and guards king lookups.
* **Draw Detection:** Threefold repetition (across game history and search tree), 50-move rule (deferring to checkmate when in check), and insufficient material (`K vs K`, `K+N vs K`, `K+B vs K`, same-colored `K+B vs K+B`).

### Search
* **Lazy SMP:** Multi-threaded search via `std::thread`, thread-local node counters (flushed periodically), depth-staggered helper workers, and immediate stop broadcasting on fixed-depth completion or UCI `stop`.
* **Lockless XOR Transposition Table:** 16-byte atomic entries (`key ^ data`), configurable `Hash` size (1–1024 MB, default 16 MB), generation-aware depth-preferred replacement, and ply-normalized mate scores.
* **Alpha-Beta Core:** Iterative deepening, aspiration windows with fail-high break, PVS, quiescence search with check evasions and leaf checkmate detection, null-move pruning (with consecutive-null and PV guards), reverse futility pruning, futility pruning, late-move pruning, late-move reductions, capped check extensions, ply-indexed killer moves, gravity-capped history heuristics, lazy move picking, and a triangular PV table.
* **Static Exchange Evaluation (SEE):** Iterative swap-list exchange evaluator supporting all piece types, x-ray discoveries, en passant, exact promotion pieces, and thresholds.

### Evaluation
* **Tapered Evaluation:** PeSTO middlegame/endgame piece values with piece-square tables, bishop pair bonus, open/semi-open rook files, rook on the 7th, doubled/isolated/passed pawn evaluation (without double-counting doubled passed pawns), knight/bishop/rook mobility, rank-aware pawn-shield king safety, and side-to-move tempo.

### UCI Support
* Asynchronous background search thread so `stop` and `quit` respond immediately.
* Options: `Threads` (1–128, default 1), `Hash` (1–1024 MB, default 16), `Clear Hash`.
* Commands: `uci`, `isready`, `ucinewgame`, `setoption`, `position startpos|fen ... moves ...`, `go depth|movetime|wtime|btime|winc|binc|movestogo|nodes|infinite`, `stop`, `perft <depth>`, `d`, `quit`.
* Outputs `info depth ... score cp|mate ... nodes ... nps ... time ... pv ...` and `bestmove 0000` on checkmate/stalemate.

## Build

Requires a C++20 compiler and CMake 3.10+.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

The compiled executable is placed at `build/engine` (Linux/macOS) or `build/Release/engine.exe` / `build/engine.exe` (Windows).

## Testing & Benchmarking

Run the smoke and correctness test suite (UCI handshake, perft, `stop`, mate/stalemate `0000`, malformed FEN handling, castling safety, node limits):

```bash
python3 test_engine.py
```

Download `fastchess` and Stockfish 16.1 (plus generate a 20-opening PGN suite) and run a calibrated gauntlet:

```bash
python3 setup_elo_test.py
python3 run_elo_test.py
```

> **Note on Elo ratings:** Previous local gauntlets against Stockfish 16.1's `UCI_Elo` (1800–2600) and `Skill Level` (5–15) bots placed VibeChess around **~2287–2356 Stockfish `UCI_Elo`** single-threaded (`tc=2+0.02`, 200 games each). Stockfish's strength limiters inject tactical blunders that fast classical alpha-beta engines punish heavily, so real CCRL-equivalent strength against non-blundering classical engines will differ.
