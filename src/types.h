#pragma once

#include <cstdint>
#include <string>

// A Bitboard is just a 64-bit unsigned integer. Each bit represents a square (0-63).
using Bitboard = uint64_t;

// Colors
enum Color { WHITE, BLACK };

// Piece Types (0-5 are specific pieces, 6 is no piece)
enum PieceType { PAWN, KNIGHT, BISHOP, ROOK, QUEEN, KING, NO_PIECE_TYPE };

// Squares (0-63). A1 is 0, H8 is 63.
// A file is column, Rank is row.
enum Square {
    A1, B1, C1, D1, E1, F1, G1, H1,
    A2, B2, C2, D2, E2, F2, G2, H2,
    A3, B3, C3, D3, E3, F3, G3, H3,
    A4, B4, C4, D4, E4, F4, G4, H4,
    A5, B5, C5, D5, E5, F5, G5, H5,
    A6, B6, C6, D6, E6, F6, G6, H6,
    A7, B7, C7, D7, E7, F7, G7, H7,
    A8, B8, C8, D8, E8, F8, G8, H8,
    NO_SQUARE
};

namespace Types {
    // Helper to get the rank (0-7) of a square
    inline int rank_of(Square sq) { return sq >> 3; }
    
    // Helper to get the file (0-7) of a square
    inline int file_of(Square sq) { return sq & 7; }

    // Helper to validate a real board square (0-63)
    inline bool is_valid_square(Square sq) { return sq >= A1 && sq <= H8; }

    // Helper to print a square as a string (e.g. "e4")
    inline std::string square_to_string(Square sq) {
        if (sq == NO_SQUARE) return "-";
        char fileChar = 'a' + file_of(sq);
        char rankChar = '1' + rank_of(sq);
        return { fileChar, rankChar };
    }
}
