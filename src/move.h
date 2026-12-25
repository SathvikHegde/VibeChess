#pragma once
#include <cstdint>
#include "types.h"

/*
A move is tightly packed into a 16-bit integer for performance.
Bits  0-5  : From Square (0-63)
Bits  6-11 : To Square (0-63)
Bits 12-15 : Move Flags
*/

enum MoveFlag {
    QUIET_MOVE = 0,
    DOUBLE_PAWN_PUSH = 1,
    KING_CASTLE = 2,
    QUEEN_CASTLE = 3,
    CAPTURE = 4,              // 0100
    EP_CAPTURE = 5,           // 0101
    
    KNIGHT_PROMOTION = 8,     // 1000
    BISHOP_PROMOTION = 9,     // 1001
    ROOK_PROMOTION = 10,      // 1010
    QUEEN_PROMOTION = 11,     // 1011
    
    KNIGHT_PROMO_CAPTURE = 12,// 1100
    BISHOP_PROMO_CAPTURE = 13,// 1101
    ROOK_PROMO_CAPTURE = 14,  // 1110
    QUEEN_PROMO_CAPTURE = 15  // 1111
};

class Move {
    uint16_t data;
public:
    Move() : data(0) {}
    explicit Move(uint16_t raw_data) : data(raw_data) {}
    Move(Square from, Square to, uint16_t flags) {
        data = (from) | (to << 6) | (flags << 12);
    }

    inline uint16_t raw() const { return data; }
    inline bool is_null() const { return data == 0; }
    inline bool operator==(const Move& other) const { return data == other.data; }
    inline bool operator!=(const Move& other) const { return data != other.data; }
    
    inline Square from() const { return static_cast<Square>(data & 0x3F); }
    inline Square to() const { return static_cast<Square>((data >> 6) & 0x3F); }
    inline uint16_t flags() const { return (data >> 12); }
    
    // We can cleverly check flags because of how the enums are structured:
    // Captures always have the 3rd bit set (4)
    inline bool is_capture() const { return (flags() & 4); }
    // Promotions always have the 4th bit set (8)
    inline bool is_promotion() const { return (flags() & 8); }
    
    // Returns UCI compatible string (e.g., "e2e4", "e7e8q", or "0000" for null move)
    std::string to_string() const {
        if (is_null()) return "0000";
        std::string s = Types::square_to_string(from()) + Types::square_to_string(to());
        if (is_promotion()) {
            int p = flags() & 3; // 0=Knight, 1=Bishop, 2=Rook, 3=Queen
            if (p == 0) s += 'n';
            else if (p == 1) s += 'b';
            else if (p == 2) s += 'r';
            else if (p == 3) s += 'q';
        }
        return s;
    }
};
