#pragma once
#include "board.h"
#include "move.h"
#include <atomic>

namespace Search {
    extern int NUMBER_OF_THREADS;
    extern const int INF;
    // Finds the best move using Minimax with Alpha-Beta Pruning
    Move find_best_move(Board& board, int target_depth, long long time_allocated_ms = -1);
}
