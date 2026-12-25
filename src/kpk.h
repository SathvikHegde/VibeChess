#pragma once
#include "types.h"

namespace KPK {
    // Initializes the exact K+P vs K bitbase via retrograde analysis (~1 ms).
    void init();

    // Returns true if the position (White pawn normalized to side `stronger`) is a win for `stronger`,
    // false if it is a draw. Expects valid king squares, pawn on rank 2..7 (8..55), and legal side-to-move.
    bool probe(Square white_king, Square black_king, Square white_pawn, Color side_to_move);
}
