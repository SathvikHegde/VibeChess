<h1 align="center">
  <br>VibeChess
  <br>
</h1>
<h4 align="center">An elite tournament-tier C++ UCI Chess Engine engineered from scratch.</h4>

<p align="center">
  <img src="https://img.shields.io/badge/C++-00599C?style=for-the-badge&logo=c%2B%2B&logoColor=white" alt="C++">
  <img src="https://img.shields.io/badge/CMake-064F8C?style=for-the-badge&logo=cmake&logoColor=white" alt="CMake">
  <img src="https://img.shields.io/badge/ELO-1635+-brightgreen?style=for-the-badge" alt="ELO">
</p>

VibeChess is a powerful, lightning-fast classical chess engine natively built in C++. By utilizing hardware-level Bitboards and a massive suite of Alpha-Beta pruning extensions, it calculates millions of positions per second and currently competes at a **1635+ ELO** standard.

*Note: VibeChess is a pure "Classical" AI. Every drop of positional intuition was mathematically hardcoded. It uses no external Neural Networks or Machine Learning models.*

## ⚡ Core Architecture

### Move Generation & Bitboards
*   **Magic Bitboards**: Implemented for `O(1)` sliding piece move generation using sparse pseudo-random 64-bit array caching.
*   **Zobrist Hashing**: A rolling dynamic 64-bit hash creating a unique fingerprint for every board state instantly.

### Elite Search Algorithms
*   **Lazy SMP (Symmetric Multiprocessing)**: Multi-threaded scaling via `std::thread` and `thread_local` memory isolation, effortlessly crunching millions of nodes cooperatively.
*   **Quiescence TT Caching**: The engine caches its tactical Quiescence blast sequences natively inside the Transposition Table, preventing massive redundant recalculations.
*   **Incremental Aspiration Windows**: Tight bounds placed on the search branch that dynamically double during Fail-Highs/Lows to prevent explosive Horizon recalculations.
*   **Iterative Deepening**: Dynamically broadens its search depth progressively, preventing time-outs and heavily seeding the hash cache. 

### Pruning Arsenal
*   **Futility & Reverse Futility (RFP)**: Aggressively cuts off branches where the engine's static evaluation proves the position is mathematically unrecoverable.
*   **Static Exchange Evaluation (SEE)**: Trims losing capture sequences mechanically without ever simulating the board states.
*   **Late Move Pruning (LMP) & Reductions (LMR)**: Dynamically skips or aggressively weakens calculation depth for poorly ordered quiet moves.
*   **Null Move Pruning (NMP)**: Deliberately simulates "skipping a turn" to trigger massive cutoff bombs.

---

## 🛠️ Compilation

VibeChess utilizes `CMake` as its build system. Use `Release` mode when testing, as `Debug` mode disables loop unrolling and is catastrophically slower.

```bash
mkdir build
cd build
cmake ..
cmake --build . --config Release
```

## 🎮 Playing the Engine

VibeChess operates strictly on the Universal Chess Interface (UCI). You can load the compiled `engine.exe` directly into any standard GUI (such as **Arena Chess, En Croissant, or CuteChess**) to visually play against it natively!

To interface inside the terminal:
```bash
> ./engine
uci
id name VibeChess
uciok
setoption name Threads value 4
position startpos moves e2e4 e7e5 
go movetime 1000
... (engine calculates)
bestmove g1f3
```
