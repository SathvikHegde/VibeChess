#pragma once
#include "types.h"
#include "board.h"
#include "move.h"

namespace MoveGen {
    // Fixed-capacity stack-allocated move list (avoids heap allocations per node).
    struct MoveList {
        Move moves[256];
        int count = 0;

        inline void clear() { count = 0; }
        inline void push_back(const Move& m) { moves[count++] = m; }
        inline int size() const { return count; }
        inline bool empty() const { return count == 0; }
        inline Move* begin() { return moves; }
        inline Move* end() { return moves + count; }
        inline const Move* begin() const { return moves; }
        inline const Move* end() const { return moves + count; }
        inline Move& operator[](int i) { return moves[i]; }
        inline const Move& operator[](int i) const { return moves[i]; }
    };

    // Attack tables for leaping pieces
    extern Bitboard pawn_attacks[2][64];
    extern Bitboard knight_attacks[64];
    extern Bitboard king_attacks[64];

    // Initialize all pre-calculated attack tables
    void init();

    // Sliding continuous attacks (via precomputed magic bitboards)
    Bitboard get_bishop_attacks(Square sq, Bitboard blockers);
    Bitboard get_rook_attacks(Square sq, Bitboard blockers);
    Bitboard get_queen_attacks(Square sq, Bitboard blockers);

    enum GenMode { GEN_ALL = 0, GEN_CAPTURES = 1, GEN_QUIETS = 2 };

    // Generate pseudo-legal moves into a stack-allocated MoveList.
    void generate_moves(const Board& board, MoveList& moves, GenMode mode);
    inline void generate_moves(const Board& board, MoveList& moves, bool captures_only = false) {
        generate_moves(board, moves, captures_only ? GEN_CAPTURES : GEN_ALL);
    }

    // Check if a square is attacked by a given color
    bool is_square_attacked(const Board& board, Square sq, Color by_color);

    // Static Exchange Evaluation (SEE) with iterative swap-list and x-ray discovery.
    bool see_capture(const Board& board, const Move& move, int threshold = 0);

    // Run perft
    uint64_t perft(Board& board, int depth);
}
