# VibeChess

A pure classical C++20 UCI chess engine built from scratch with bitboards, lockless Lazy SMP, and alpha-beta search. No neural networks or external engine dependencies.

## Architecture

### Board Representation & Move Generation
* **Precomputed Magic Bitboards & BMI2 PEXT:** `O(1)` sliding piece attack lookups using hardware `_pext_u64` on BMI2-capable CPUs (excluding Zen 1/2), falling back to embedded, collision-verified 64-bit magic constants (`src/magic.h`, `src/magic.cpp`).
* **Mailbox & Incremental State:** `uint8_t mailbox[64]` alongside bitboards, `UndoState` with `make_move`/`unmake_move`, and incremental Zobrist `hash`, `pawn_hash`, `minor_hash`, tapered `psqt_mg`/`psqt_eg`, and `phase` (`src/board.h`, `src/board.cpp`).
* **Staged Move Generation:** Fixed-capacity stack `MoveGen::MoveList` with `GEN_ALL`, `GEN_CAPTURES`, and `GEN_QUIETS` modes so quiet moves are skipped on TT or good-capture cutoffs (`src/movegen.h`, `src/movegen.cpp`).
* **Strict FEN Validation:** Rejects malformed/short FENs, strips impossible castling rights when rooks/kings are absent, and guards king lookups.
* **Draw Detection:** Threefold repetition (across game history and search tree), 50-move rule (deferring to checkmate when in check), and insufficient material (`K vs K`, `K+N vs K`, `K+B vs K`, same-colored `K+B vs K+B`).

### Search
* **Lazy SMP:** Multi-threaded search via `std::thread`, thread-local node counters (flushed periodically), depth-staggered helper workers, and immediate stop broadcasting on fixed-depth completion or UCI `stop`.
* **4-Entry Lockless XOR Transposition Table:** 16-byte atomic entries (`key ^ data`) packed 4 per 64-byte cache line with cached `static_eval`, `tt_pv` flag, configurable `Hash` size (1–1024 MB, default 16 MB), age/depth-aware bucket replacement, prefetching, and ply-normalized mate scores (`src/tt.h`, `src/tt.cpp`).
* **Alpha-Beta Core:** Iterative deepening, aspiration windows with fail-high break, PVS, quiescence search with check evasions/leaf checkmate/delta pruning, `improving` heuristic, IIR, razoring, RFP, dynamic NMP with high-depth verification search, ProbCut, singular extensions with double extension/multi-cut/negative extension, LMP, quiet history pruning, pre-move quiet & bad-capture SEE pruning, logarithmic LMR table with `tt_pv`/history/improving/cutnode/killer adjustments and do-deeper/shallower re-search, capped check extensions, ply-indexed killers, countermoves, 1/2/4-ply continuation history, capture history, gravity-capped history with malus, pawn-hash & minor-hash correction history, full staged move generation (TT → good captures → quiets → bad captures), triangular PV table, and node-fraction dynamic time management (`src/search.cpp`).
* **Static Exchange Evaluation (SEE):** Iterative swap-list exchange evaluator with fast early-exits supporting captures, quiet moves, x-ray discoveries, en passant, exact promotion pieces, and thresholds.

### Evaluation
* **Texel-Tuned Tapered Classical HCE (No NNUE):** Pure handcrafted linear evaluation tuned via multi-threaded BCE Adam Texel tuning (`tools/texel/tuner.cpp`) on 725,000 quiet labeled positions (90/10 train/val split, 1D smoothness regularization `1e-9`, normalized to `P = 100 cp`; `val_BCE: 0.37450 → 0.37239`, `val_MSE: 0.05378 → 0.05356`). Includes a thread-local Pawn Hash Table, safe + queen mobility, doubled/isolated/backward/phalanx/connected pawns, pawn islands, candidate & passed pawns (protected, blocked, free, king distance, rook behind, unstoppable rule-of-the-square), open/semi-open/king-file/doubled-open/7th/connected rooks, knight/bishop outposts, minor behind pawn, trapped bishop, bad bishop, piece–total-pawn synergy (open vs closed boards), space, rank-aware pawn shield & storm, queen-scaled king-ring danger curve, weak king-zone squares, safe & contact checks, threats, rich endgame scaling (OCB, 0-pawn leads, wrong-colored bishop + rook pawn), lone-king mop-up, and tempo (`src/evaluate.cpp`).
* **Exact `K+P vs K` Bitbase:** 196,608-state retrograde tablebase initialized in ~12 ms (`src/kpk.h`, `src/kpk.cpp`) returning exact win/draw evaluations for 3-piece pawn endgames.

### UCI Support
* Asynchronous background search thread so `stop` and `quit` respond immediately.
* Options: `Threads` (1–128, default 1), `Hash` (1–1024 MB, default 16), `Clear Hash`.
* Commands: `uci`, `isready`, `ucinewgame`, `setoption`, `position startpos|fen ... moves ...`, `go depth|movetime|wtime|btime|winc|binc|movestogo|nodes|infinite`, `stop`, `bench [depth]`, `perft <depth>`, `d`, `quit`.
* Outputs `info depth ... score cp|mate ... nodes ... nps ... time ... pv ...` and `bestmove 0000` on checkmate/stalemate.

## Build

Requires a C++20 compiler and CMake 3.10+.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

The compiled executable is placed at `build/engine` (Linux/macOS) or `build/Release/engine.exe` / `build/engine.exe` (Windows).

For maximum strength, build with two-pass Profile-Guided Optimization (GCC):

```bash
mkdir -p /tmp/vc_pgo
g++ -std=c++20 -O3 -march=native -flto -pthread -fprofile-generate=/tmp/vc_pgo \
    src/main.cpp src/board.cpp src/movegen.cpp src/evaluate.cpp src/kpk.cpp \
    src/search.cpp src/uci.cpp src/tt.cpp src/magic.cpp -o build/engine
printf "bench 10\nquit\n" | ./build/engine
g++ -std=c++20 -O3 -march=native -flto -pthread -fprofile-use=/tmp/vc_pgo -fprofile-correction \
    src/main.cpp src/board.cpp src/movegen.cpp src/evaluate.cpp src/kpk.cpp \
    src/search.cpp src/uci.cpp src/tt.cpp src/magic.cpp -o build/engine
rm -rf /tmp/vc_pgo
```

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

> **Benchmark:** Across a 480-game single-threaded gauntlet (`tc=2+0.02`, `8moves_v3.pgn`, `Hash=16`, 60 games per opponent) anchored to live **CCRL Blitz 2+1** ratings across two independent engine families (`Weiss 0.10` 2847, `Weiss 1.0` 2896, `Stash 25.0` 2932, `Weiss 1.2` 3055, `Stash 28.0` 3082, `Weiss 1.3` 3138, `Stash 30.0` 3153, `Weiss 1.4` 3255), the final PGO build scored **3007.1 ± 33.4 CCRL Blitz** (95% CI: `2973.7–3040.4`), with 0 timeouts, 0 crashes, and 0 illegal moves. Combined with the preceding 400-game gauntlet on the same search/eval base (**3006.4 ± 36.5**), the 880-game joint logistic MLE is **3006.8 ± 24.6 CCRL Blitz** (95% CI: `2982.1–3031.4`). Note: local matches were run at `2+0.02` bullet on an Intel Core Ultra 5 226V, while CCRL Blitz anchors are `2+1` on CCRL reference hardware.
