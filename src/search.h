#pragma once
#include "board.h"
#include "move.h"
#include <cstdint>
#include <vector>

namespace Search {
    extern int NUMBER_OF_THREADS;
    extern const int INF;
    extern const int MAX_PLY;

    // Signals any active search to stop immediately.
    void stop();

    // Sets game-history Zobrist hashes ending with the current root position.
    void set_position_history(const std::vector<uint64_t>& hashes);

    // Finds the best move using Lazy SMP Alpha-Beta search with iterative deepening.
    Move find_best_move(Board& board, int target_depth, long long hard_time_ms = -1,
                        long long node_limit = -1, long long soft_time_ms = -1, bool silent = false);

    // Fixed-depth deterministic benchmark across a suite of positions.
    void bench(int depth = 9);
}
