#pragma once
#include "types.h"
#include <bit>
#include <cstdint>
#include <string>

namespace Bitboards {
    // Helper functions for manipulating a single bitboard
    inline void set_bit(Bitboard& bb, Square sq) { bb |= (1ULL << sq); }
    inline void clear_bit(Bitboard& bb, Square sq) { bb &= ~(1ULL << sq); }
    inline bool get_bit(Bitboard bb, Square sq) { return (bb & (1ULL << sq)) != 0; }
    
    // Popcount gets the number of 1s in the integer
    inline int count_bits(Bitboard bb) { return std::popcount(bb); }

    // Get the index of the lowest set bit (0-63)
    inline int lsb(Bitboard bb) {
        return std::countr_zero(bb);
    }

    // Get the index of the lowest set bit and clear it
    inline int pop_lsb(Bitboard& bb) {
        int sq = lsb(bb);
        bb &= bb - 1; 
        return sq;
    }

    // Print a single bitboard nicely
    void print(Bitboard bb);
}

class Board {
public:
    // piece_bb[Color][PieceType]
    // colors: 0=White, 1=Black
    // piece: 0=Pawn, 1=Knight, 2=Bishop, 3=Rook, 4=Queen, 5=King
    Bitboard pieces[2][6] = {{0}};

    // Composite bitboards for faster lookups
    Bitboard colors[2] = {0};
    Bitboard all_pieces = 0;

    // Game state
    Color side_to_move = WHITE;
    Square en_passant = NO_SQUARE;
    
    // Castling right bits:
    // 1: White Kingside (K)
    // 2: White Queenside (Q)
    // 4: Black Kingside (k)
    // 8: Black Queenside (q)
    int castling_rights = 0;

    int half_move_clock = 0;
    int full_move_number = 1;
    uint64_t hash = 0;

    // Initialize board with a FEN string. Returns false if malformed (leaving board unchanged).
    bool load_fen(const std::string& fen);
    
    // Apply a move. Returns true if legal, false if illegal (e.g. leaves king in check)
    bool make_move(const class Move& m);

    // Swap sides quickly for Null Move Pruning
    void make_null_move();

    // Helper
    Square get_king_square(Color c) const;
    bool is_insufficient_material() const;

    // Print the entire chess board state
    void print() const;
    
    static const std::string START_FEN;

private:
    void update_composite_bitboards();
};
