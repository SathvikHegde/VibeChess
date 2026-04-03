# VibeChess Engine

VibeChess is a powerful, C++ UCI-compatible chess engine. Built from the ground up to utilize advanced chess search concepts, the engine dynamically computes millions of positions per second. It currently plays at an aggressively calculated **1370 ELO** (with rapid gains coming soon).

## Core Architecture & Features

### Move Generation & Engine Mechanics
*   **Magic Bitboards**: Implemented for `O(1)` sliding piece move generation using sparse pseudo-random 64-bit hashing.
*   **Zobrist Hashing**: A rolling dynamic hash creating a unique fingerprint for every board state to utilize high-speed transpositions.

### Search Algorithm Framework
*   **Negamax Alpha-Beta**: The traditional recursive search algorithm optimized for branch pruning.
*   **Iterative Deepening**: Dynamically broadens its search depth iteratively, preventing time-outs and heavily seeding the hash cache.
*   **Quiescence Search**: Solves the Horizon effect by fiercely forcing the tree to continue calculating through any active capture sequences until the board is "quiet".

### Transpositions & Optimizations
*   **Transposition Table**: A massive caching system to instantly recall variations previously computed in parallel lines.
*   **Null Move Pruning**: Aggressively simulates "skipping a turn" to rapidly prove deep positional dominances and slash the search tree in half.
*   **Late Move Reductions (LMR)**: Highly skeptical of poorly ordered moves, safely analyzing them at extremely shallow depths to save computational power.

### Move Ordering Heuristics
Because Alpha-beta relies entirely on seeing the best moves first, VibeChess employs stringent sorting:
*   **TT Move Probing**: Always searches what it discovered in past depths first.
*   **MVV-LVA**: "Most Valuable Victim - Least Valuable Attacker" - Orders tactical captures by severity (e.g. Pawn takes Queen).
*   **Killer Heuristics**: Remembers quiet moves that successfully caused devastating cut-offs in sibling branches.
*   **History Heuristics**: Globally records non-tactical moves that mathematically proved success anywhere inside the tree.

---

## Compilation

VibeChess utilizes `CMake` as its build system. Use `Release` mode when testing, as `Debug` mode is catastrophically slower.

```bash
mkdir build
cd build
cmake ..
cmake --build . --config Release
```

## Running & Interfacing

VibeChess operates strictly on the Universal Chess Interface (UCI). You can load the compiled executable directly into any standard GUI (such as Arena Chess, Fritz, or En Croissant) to visually battle the engine or pit it against Stockfish!

To play natively inside the terminal:
```bash
> ./engine
uci
id name VibeChess
uciok
position startpos moves e2e4 e7e5 
go movetime 1000
... (engine calculates)
bestmove g1f3
```
