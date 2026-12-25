#include "magic.h"
#include "board.h"
#include <algorithm>
#include <bit>
#include <cstdlib>
#include <iostream>
#include <vector>

namespace Magics {
    Bitboard rook_table[64][4096];
    Bitboard bishop_table[64][512];
    Bitboard rook_masks[64];
    Bitboard bishop_masks[64];
    uint64_t rook_magics[64];
    uint64_t bishop_magics[64];
    int rook_shifts[64];
    int bishop_shifts[64];

    constexpr uint64_t PRECOMPUTED_BISHOP_MAGICS[64] = {
        0x0088201082214102ULL, 0x0010100101042905ULL, 0x1010013043002902ULL, 0x9188048108102000ULL,
        0x0002021010100000ULL, 0x04060910b8804000ULL, 0x000400d404201024ULL, 0x0001040088945006ULL,
        0x2040080801041400ULL, 0x104804080a004a10ULL, 0x14c010208081000cULL, 0x4000c44106201000ULL,
        0x08142c04e0810060ULL, 0x4200008804400004ULL, 0x0100440402090400ULL, 0x00500a0222022210ULL,
        0x1020604802540820ULL, 0x0020012404041060ULL, 0x4404002848002100ULL, 0x0406404401020000ULL,
        0x0001028820081820ULL, 0x1080400808080410ULL, 0x0011020848080408ULL, 0x0008201a020104c0ULL,
        0x8009208044041020ULL, 0x4d01100189100100ULL, 0x20080802240a4010ULL, 0x2004080100220040ULL,
        0x0011001201004000ULL, 0x001080800908200cULL, 0x0604030105882184ULL, 0x083f0044c0240410ULL,
        0x0290508d00780800ULL, 0x00080c9000240120ULL, 0x0430a20800310800ULL, 0x0000240400080120ULL,
        0x0020420020920080ULL, 0x0250100080004048ULL, 0x800c0082800a0828ULL, 0x0081120201002111ULL,
        0x508202a02000c441ULL, 0x0004211108005040ULL, 0x0025001082061004ULL, 0x0002820202000429ULL,
        0x000c480100404404ULL, 0x0898050800200604ULL, 0x0320029220410a00ULL, 0x0031020420440100ULL,
        0x1408421070480300ULL, 0x4045008894600850ULL, 0x0084020108d80644ULL, 0x0041402042020000ULL,
        0x40820011420200a0ULL, 0x40240a9001220042ULL, 0x840808100c8a1000ULL, 0x0011102489004440ULL,
        0x8082884410010800ULL, 0x9411023101101010ULL, 0x0480112084008800ULL, 0x9080880280420210ULL,
        0x4180203010220222ULL, 0x2810928411424200ULL, 0x4406200344080880ULL, 0x4020081101040012ULL
    };

    constexpr uint64_t PRECOMPUTED_ROOK_MAGICS[64] = {
        0x4880001080400020ULL, 0x0040004010002000ULL, 0x0880088010002000ULL, 0x0880080005801000ULL,
        0x0900080002041100ULL, 0x4100020400088100ULL, 0x0400008210142d08ULL, 0x0900093181420100ULL,
        0x4010802080004000ULL, 0x1011c01002406001ULL, 0x1020801000802004ULL, 0x8400808008001000ULL,
        0x7002808008000400ULL, 0x1002000904020010ULL, 0x900700020014a100ULL, 0x6002000049020884ULL,
        0x0220008080004000ULL, 0x00a0008080400020ULL, 0x0800410020001900ULL, 0x3182020008401021ULL,
        0x0000d10008010500ULL, 0xf406008002800400ULL, 0x8000040008100102ULL, 0x201036001045008cULL,
        0x1080004840002008ULL, 0x0c28200040100840ULL, 0x0400208200420010ULL, 0x040010010021000aULL,
        0x2804080080040080ULL, 0x0000040080020080ULL, 0x8900818400100802ULL, 0x600000860004410cULL,
        0x1008400089800820ULL, 0x2020200080804000ULL, 0x0108882000801000ULL, 0x0001250009001000ULL,
        0x0040080101000410ULL, 0x0024000200800480ULL, 0x0808229004000841ULL, 0x020410408200170cULL,
        0x4204804000228000ULL, 0x8000500820044000ULL, 0x0820040200101000ULL, 0x0b05011000090020ULL,
        0x0100080004008080ULL, 0x2c40020004008080ULL, 0x0c02008001004040ULL, 0x16200300c0a2000cULL,
        0x0600805022050200ULL, 0x0008290040008100ULL, 0x4201041440200100ULL, 0x2801080010008180ULL,
        0x0008000400088080ULL, 0x0802012488300200ULL, 0xc000800100020080ULL, 0x6200800073000180ULL,
        0x0009014080021461ULL, 0x0000820044230016ULL, 0x0682001020084082ULL, 0x2000610034095001ULL,
        0x0801002410080013ULL, 0x0002008108100402ULL, 0x08001000c1021804ULL, 0x003008310040840aULL
    };

    Bitboard get_bishop_attacks_slow(Square sq, Bitboard blockers) {
        Bitboard attacks = 0;
        int r = Types::rank_of(sq);
        int f = Types::file_of(sq);
        for (int ir = r + 1, ff = f + 1; ir <= 7 && ff <= 7; ++ir, ++ff) {
            Bitboard b = 1ULL << (ir * 8 + ff);
            attacks |= b;
            if (blockers & b) break;
        }
        for (int ir = r - 1, ff = f + 1; ir >= 0 && ff <= 7; --ir, ++ff) {
            Bitboard b = 1ULL << (ir * 8 + ff);
            attacks |= b;
            if (blockers & b) break;
        }
        for (int ir = r + 1, ff = f - 1; ir <= 7 && ff >= 0; ++ir, --ff) {
            Bitboard b = 1ULL << (ir * 8 + ff);
            attacks |= b;
            if (blockers & b) break;
        }
        for (int ir = r - 1, ff = f - 1; ir >= 0 && ff >= 0; --ir, --ff) {
            Bitboard b = 1ULL << (ir * 8 + ff);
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
        for (int ff = f + 1; ff <= 7; ++ff) {
            Bitboard b = 1ULL << (r * 8 + ff);
            attacks |= b;
            if (blockers & b) break;
        }
        for (int ff = f - 1; ff >= 0; --ff) {
            Bitboard b = 1ULL << (r * 8 + ff);
            attacks |= b;
            if (blockers & b) break;
        }
        return attacks;
    }

    Bitboard generate_bishop_mask(Square sq) {
        Bitboard attacks = 0;
        int r = Types::rank_of(sq), f = Types::file_of(sq);
        for (int ir = r + 1, ff = f + 1; ir <= 6 && ff <= 6; ++ir, ++ff) attacks |= (1ULL << (ir * 8 + ff));
        for (int ir = r - 1, ff = f + 1; ir >= 1 && ff <= 6; --ir, ++ff) attacks |= (1ULL << (ir * 8 + ff));
        for (int ir = r + 1, ff = f - 1; ir <= 6 && ff >= 1; ++ir, --ff) attacks |= (1ULL << (ir * 8 + ff));
        for (int ir = r - 1, ff = f - 1; ir >= 1 && ff >= 1; --ir, --ff) attacks |= (1ULL << (ir * 8 + ff));
        return attacks;
    }

    Bitboard generate_rook_mask(Square sq) {
        Bitboard attacks = 0;
        int r = Types::rank_of(sq), f = Types::file_of(sq);
        for (int ir = r + 1; ir <= 6; ++ir) attacks |= (1ULL << (ir * 8 + f));
        for (int ir = r - 1; ir >= 1; --ir) attacks |= (1ULL << (ir * 8 + f));
        for (int ff = f + 1; ff <= 6; ++ff) attacks |= (1ULL << (r * 8 + ff));
        for (int ff = f - 1; ff >= 1; --ff) attacks |= (1ULL << (r * 8 + ff));
        return attacks;
    }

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

    void init() {
        for (int sq = 0; sq < 64; sq++) {
            bishop_masks[sq] = generate_bishop_mask(static_cast<Square>(sq));
            rook_masks[sq] = generate_rook_mask(static_cast<Square>(sq));

            int b_bits = std::popcount(bishop_masks[sq]);
            int r_bits = std::popcount(rook_masks[sq]);

            bishop_shifts[sq] = 64 - b_bits;
            rook_shifts[sq] = 64 - r_bits;

            bishop_magics[sq] = PRECOMPUTED_BISHOP_MAGICS[sq];
            rook_magics[sq] = PRECOMPUTED_ROOK_MAGICS[sq];

            std::fill(std::begin(bishop_table[sq]), std::end(bishop_table[sq]), 0ULL);
            std::vector<bool> b_used(512, false);
            int num_b_occ = 1 << b_bits;
            for (int i = 0; i < num_b_occ; i++) {
                Bitboard occ = set_occupancy(i, b_bits, bishop_masks[sq]);
#ifdef USE_PEXT
                int idx = static_cast<int>(_pext_u64(occ, bishop_masks[sq]));
#else
                int idx = static_cast<int>((occ * bishop_magics[sq]) >> bishop_shifts[sq]);
#endif
                Bitboard atk = get_bishop_attacks_slow(static_cast<Square>(sq), occ);
                if (b_used[idx] && bishop_table[sq][idx] != atk) {
                    std::cerr << "Fatal: bishop magic collision on square " << sq << "\n";
                    std::abort();
                }
                b_used[idx] = true;
                bishop_table[sq][idx] = atk;
            }

            std::fill(std::begin(rook_table[sq]), std::end(rook_table[sq]), 0ULL);
            std::vector<bool> r_used(4096, false);
            int num_r_occ = 1 << r_bits;
            for (int i = 0; i < num_r_occ; i++) {
                Bitboard occ = set_occupancy(i, r_bits, rook_masks[sq]);
#ifdef USE_PEXT
                int idx = static_cast<int>(_pext_u64(occ, rook_masks[sq]));
#else
                int idx = static_cast<int>((occ * rook_magics[sq]) >> rook_shifts[sq]);
#endif
                Bitboard atk = get_rook_attacks_slow(static_cast<Square>(sq), occ);
                if (r_used[idx] && rook_table[sq][idx] != atk) {
                    std::cerr << "Fatal: rook magic collision on square " << sq << "\n";
                    std::abort();
                }
                r_used[idx] = true;
                rook_table[sq][idx] = atk;
            }
        }
    }
}
