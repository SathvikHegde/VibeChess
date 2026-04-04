#include "magic.h"
#include "board.h"
#include <random>
#include <iostream>
#include <bit>

namespace Magics {
    Bitboard rook_table[64][4096];
    Bitboard bishop_table[64][512];
    Bitboard rook_masks[64];
    Bitboard bishop_masks[64];
    uint64_t rook_magics[64];
    uint64_t bishop_magics[64];
    int rook_shifts[64];
    int bishop_shifts[64];

    uint64_t random_uint64() {
        static std::mt19937_64 rng(1337); // Seed
        return rng();
    }
    
    // Sparse randoms work best for magics
    uint64_t random_fewbits() {
        return random_uint64() & random_uint64() & random_uint64();
    }

    Bitboard get_bishop_attacks_slow(Square sq, Bitboard blockers) {
        Bitboard attacks = 0;
        int r = Types::rank_of(sq);
        int f = Types::file_of(sq);
        for (int ir = r + 1, _if = f + 1; ir <= 7 && _if <= 7; ++ir, ++_if) {
            Bitboard b = 1ULL << (ir * 8 + _if);
            attacks |= b;
            if (blockers & b) break;
        }
        for (int ir = r - 1, _if = f + 1; ir >= 0 && _if <= 7; --ir, ++_if) {
            Bitboard b = 1ULL << (ir * 8 + _if);
            attacks |= b;
            if (blockers & b) break;
        }
        for (int ir = r + 1, _if = f - 1; ir <= 7 && _if >= 0; ++ir, --_if) {
            Bitboard b = 1ULL << (ir * 8 + _if);
            attacks |= b;
            if (blockers & b) break;
        }
        for (int ir = r - 1, _if = f - 1; ir >= 0 && _if >= 0; --ir, --_if) {
            Bitboard b = 1ULL << (ir * 8 + _if);
            attacks |= b;
            if (blockers & b) break;
        }
        return attacks;
    }

    Bitboard get_rook_attacks_slow(Square sq, Bitboard blockers) {
        Bitboard attacks = 0;
        int r = Types::rank_of(sq);
        int f = Types::file_of(sq);
        for (int ir = r + 1; ir <= 7; ++ir) {
            Bitboard b = 1ULL << (ir * 8 + f);
            attacks |= b;
            if (blockers & b) break;
        }
        for (int ir = r - 1; ir >= 0; --ir) {
            Bitboard b = 1ULL << (ir * 8 + f);
            attacks |= b;
            if (blockers & b) break;
        }
        for (int _if = f + 1; _if <= 7; ++_if) {
            Bitboard b = 1ULL << (r * 8 + _if);
            attacks |= b;
            if (blockers & b) break;
        }
        for (int _if = f - 1; _if >= 0; --_if) {
            Bitboard b = 1ULL << (r * 8 + _if);
            attacks |= b;
            if (blockers & b) break;
        }
        return attacks;
    }

    Bitboard generate_bishop_mask(Square sq) {
        Bitboard attacks = 0;
        int r = Types::rank_of(sq), f = Types::file_of(sq);
        for (int ir = r + 1, _if = f + 1; ir <= 6 && _if <= 6; ++ir, ++_if) attacks |= (1ULL << (ir * 8 + _if));
        for (int ir = r - 1, _if = f + 1; ir >= 1 && _if <= 6; --ir, ++_if) attacks |= (1ULL << (ir * 8 + _if));
        for (int ir = r + 1, _if = f - 1; ir <= 6 && _if >= 1; ++ir, --_if) attacks |= (1ULL << (ir * 8 + _if));
        for (int ir = r - 1, _if = f - 1; ir >= 1 && _if >= 1; --ir, --_if) attacks |= (1ULL << (ir * 8 + _if));
        return attacks;
    }

    Bitboard generate_rook_mask(Square sq) {
        Bitboard attacks = 0;
        int r = Types::rank_of(sq), f = Types::file_of(sq);
        for (int ir = r + 1; ir <= 6; ++ir) attacks |= (1ULL << (ir * 8 + f));
        for (int ir = r - 1; ir >= 1; --ir) attacks |= (1ULL << (ir * 8 + f));
        for (int _if = f + 1; _if <= 6; ++_if) attacks |= (1ULL << (r * 8 + _if));
        for (int _if = f - 1; _if >= 1; --_if) attacks |= (1ULL << (r * 8 + _if));
        return attacks;
    }

    int count_bits(Bitboard b) { return std::popcount(b); }
    
    Bitboard set_occupancy(int index, int bits_in_mask, Bitboard attack_mask) {
        Bitboard occupancy = 0;
        for (int i = 0; i < bits_in_mask; i++) {
            int square = std::countr_zero(attack_mask);
            attack_mask &= attack_mask - 1; 
            if (index & (1 << i)) {
                occupancy |= (1ULL << square);
            }
        }
        return occupancy;
    }

    uint64_t find_magic(Square sq, int m, bool is_bishop) {
        Bitboard mask = is_bishop ? generate_bishop_mask(sq) : generate_rook_mask(sq);
        int num_bits = count_bits(mask);
        int num_occupancies = 1 << num_bits;
        
        std::vector<Bitboard> occupancies(num_occupancies);
        std::vector<Bitboard> attacks(num_occupancies);
        std::vector<Bitboard> used(4096, 0); 
        
        for (int i = 0; i < num_occupancies; i++) {
            occupancies[i] = set_occupancy(i, num_bits, mask);
            attacks[i] = is_bishop ? get_bishop_attacks_slow(sq, occupancies[i]) : get_rook_attacks_slow(sq, occupancies[i]);
        }
        
        for (int attempts = 0; attempts < 100000000; attempts++) {
            uint64_t magic = random_fewbits();
            if (count_bits((mask * magic) & 0xFF00000000000000ULL) < 6) continue;
            
            std::fill(used.begin(), used.end(), 0ULL);
            bool fail = false;
            for (int i = 0; i < num_occupancies; i++) {
                int index = static_cast<int>((occupancies[i] * magic) >> m);
                if (used[index] == 0) {
                    used[index] = attacks[i];
                } else if (used[index] != attacks[i]) {
                    fail = true;
                    break;
                }
            }
            if (!fail) return magic;
        }
        return 0;
    }

    void init() {
        for (int sq = 0; sq < 64; sq++) {
            bishop_masks[sq] = generate_bishop_mask(static_cast<Square>(sq));
            rook_masks[sq] = generate_rook_mask(static_cast<Square>(sq));
            
            int b_bits = count_bits(bishop_masks[sq]);
            int r_bits = count_bits(rook_masks[sq]);
            
            bishop_shifts[sq] = 64 - b_bits;
            rook_shifts[sq] = 64 - r_bits;
            
            bishop_magics[sq] = find_magic(static_cast<Square>(sq), bishop_shifts[sq], true);
            rook_magics[sq] = find_magic(static_cast<Square>(sq), rook_shifts[sq], false);
            
            // Populate the tables now that we found the magics
            int num_b_occ = 1 << b_bits;
            for (int i = 0; i < num_b_occ; i++) {
                Bitboard occ = set_occupancy(i, b_bits, bishop_masks[sq]);
                int idx = static_cast<int>((occ * bishop_magics[sq]) >> bishop_shifts[sq]);
                bishop_table[sq][idx] = get_bishop_attacks_slow(static_cast<Square>(sq), occ);
            }
            
            int num_r_occ = 1 << r_bits;
            for (int i = 0; i < num_r_occ; i++) {
                Bitboard occ = set_occupancy(i, r_bits, rook_masks[sq]);
                int idx = static_cast<int>((occ * rook_magics[sq]) >> rook_shifts[sq]);
                rook_table[sq][idx] = get_rook_attacks_slow(static_cast<Square>(sq), occ);
            }
        }
    }
}
