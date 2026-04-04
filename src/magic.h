#pragma once
#include "types.h"

namespace Magics {
    // Array sizes depend on the maximum number of bits in the mask
    // Rooks: Max 12 bits -> 4096
    // Bishops: Max 9 bits -> 512
    extern Bitboard rook_table[64][4096];
    extern Bitboard bishop_table[64][512];
    
    extern Bitboard rook_masks[64];
    extern Bitboard bishop_masks[64];
    
    extern uint64_t rook_magics[64];
    extern uint64_t bishop_magics[64];
    
    extern int rook_shifts[64];
    extern int bishop_shifts[64];

    void init();
    
    inline Bitboard get_bishop_attacks(Square sq, Bitboard blockers) {
        blockers &= bishop_masks[sq];
        int index = static_cast<int>((blockers * bishop_magics[sq]) >> bishop_shifts[sq]);
        return bishop_table[sq][index];
    }
    
    inline Bitboard get_rook_attacks(Square sq, Bitboard blockers) {
        blockers &= rook_masks[sq];
        int index = static_cast<int>((blockers * rook_magics[sq]) >> rook_shifts[sq]);
        return rook_table[sq][index];
    }
}
