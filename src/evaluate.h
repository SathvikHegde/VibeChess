#pragma once
#include "board.h"

namespace Eval {
    // Precomputes pawn structure bitboard masks (call once before spawning search threads).
    void init();

    // Returns a static evaluation of the board.
    // The score is from the perspective of the side to move (NegaMax format).
    // Positive score = side to move is winning.
    // Negative score = side to move is losing.
    int evaluate(const Board& board);

    extern const int piece_values[6];
}
