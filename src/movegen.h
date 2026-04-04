#pragma once
#include "types.h"
#include "board.h"
#include <vector>
#include "move.h"

namespace MoveGen {
    // Attack tables for leaping pieces
    extern Bitboard pawn_attacks[2][64];
    extern Bitboard knight_attacks[64];
    extern Bitboard king_attacks[64];

    // Initialize all pre-calculated attack tables
    void init();

    // Sliding continuous attacks (calculating on the fly using ray casting)
    Bitboard get_bishop_attacks(Square sq, Bitboard blockers);
    Bitboard get_rook_attacks(Square sq, Bitboard blockers);
    Bitboard get_queen_attacks(Square sq, Bitboard blockers);

    // Generate pseudo-legal moves
    std::vector<Move> generate_moves(const Board& board);

    // Check if a square is attacked by a given color
    bool is_square_attacked(const Board& board, Square sq, Color by_color);

    // Static Exchange Evaluation (SEE): mathematically determines if a sequence of captures on a square is winning.
    bool see_capture(const Board& board, const Move& move, int threshold = 0);

    // Run perft
    uint64_t perft(Board& board, int depth);
}
