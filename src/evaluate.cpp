#include "evaluate.h"
#include "kpk.h"
#include "movegen.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace Eval {
    const int piece_values[6] = { 100, 344, 384, 457, 1117, 20000 };
    const int phase_weights[6] = { 0, 1, 1, 2, 4, 0 };

    int mg_val[6] = {  100, 344, 384, 457,1117,   0 };
    int eg_val[6] = {  108, 299, 291, 572, 874,   0 };
    int mg_pst[6][64] = {
        {
               0,   0,   0,   0,   0,   0,   0,   0,
             118, 107,  98, 114,  85, 208,   4,  23,
               4,  -9,  14, -10,  20,  51,  14, -13,
             -20, -11, -19,  -9, -10,  -8, -15, -35,
             -31, -36, -22, -20, -15, -19, -28, -42,
             -38, -40, -37, -46, -37, -29, -12, -37,
             -35, -21, -38, -40, -40, -10,   6, -34,
               0,   0,   0,   0,   0,   0,   0,   0
        },
        {
            -189, -95,-132, -47,  33, -63, -35,-138,
             -64, -63,  55,   1,  27,  12,   1,  -8,
             -42,  28,   9,  27,  49,  88,  41,  41,
              -7,  30,  16,  45,  28,  53,  29,  19,
               0,  23,  31,  32,  45,  42,  39,  12,
             -16,   7,  16,  21,  39,  29,  40,  -8,
             -18, -33,  -2,  22,  25,  20,  13,   5,
             -94, -12, -22, -11,  16,  -6, -10,   9
        },
        {
             -24, -42,-122,-137, -78, -91, -51,  -7,
             -34, -12, -21, -57, -11,  28, -25, -47,
               5,  17,  29,  12,  20,  40,  31,  24,
               0,  32,  11,  46,  25,  34,  25,   5,
               0,  15,  15,  22,  38,  14,  19,  16,
              -2,  21,  20,  10,  12,  39,  22,   8,
              10,  23,  13,   8,  19,  16,  39,   6,
             -23,  19,  -2,   8,  12,  -9, -25,  -8
        },
        {
             -13,  18, -36,  14,  22, -28, -34, -38,
              16,  36,  43,  49,  62,  87,  20,  34,
             -11,  -2,  12,  -3,  -2,  13,  46,  -9,
             -30, -14,  -4,  12,   0,  14, -19, -30,
             -36, -39, -10, -10,   4,  -8,  15, -32,
             -26, -16,  -5, -11,   2,   7,   6, -22,
             -28,  -1, -14,   1,  13,  13,  -3, -56,
              -3,   3,   7,  15,  20,  18, -21,  -7
        },
        {
             -27, -41,  -1, -48,  99, 103,  80,  55,
             -22, -57, -30, -28, -49,  44,  -1,  52,
               8, -23,  17,  -9,  37,  42,  55,  48,
             -34, -25, -24, -38,  -7,   6,  -4,  -1,
              -7, -31,  -9, -23,  -5,  -4,   1, -13,
             -21,   3, -11,  -6,  -1,  -5,   6,  -9,
             -18,  -1,   7,  10,  21,  12,   0,  17,
              -5,  -2,   1,   9,  -2,  -8, -21, -62
        },
        {
            -235,  76, -12, -67,-208,-260,  39,-117,
              -9,  68,  18,  61, -63, -78,-100,-193,
              -7, -21,  72, -49, -11,  16,  88,-106,
             -97, -39, -18, -43, -66, -56, -46,-164,
            -109,  28, -37, -92, -78, -43, -59,-128,
             -62,  10,   1, -20, -34, -16,   1, -38,
              11,  42,  32, -15,  -2,  16,  39,  23,
             -29,  46,  31, -30,  21, -17,  32,  11
        }
    };
    int eg_pst[6][64] = {
        {
               0,   0,   0,   0,   0,   0,   0,   0,
              73,  79,  74,  50,  58,  21,  78,  80,
              18,  18,   4,  -3, -13, -11,   6,   8,
              -4, -15, -18, -28, -23, -23, -12, -11,
             -13, -12, -26, -25, -25, -23, -20, -20,
             -19, -17, -22, -16, -13, -17, -28, -27,
              -8, -13,  -7,  -8,   5, -10, -19, -25,
               0,   0,   0,   0,   0,   0,   0,   0
        },
        {
              -7, -10,  16, -15, -17, -16, -31, -41,
              -4,  14, -21,  11, -10, -14,  -6, -44,
              11,   8,  37,  33,  19,  11,   8, -10,
              22,  13,  39,  34,  39,  29,  22,  15,
              17,  10,  29,  31,  25,  24,  23,  16,
             -13,  -6,  -6,  11,   5,  -9, -23,  -5,
             -23,  -5,  -9, -11, -11, -21, -15, -28,
              -6, -23, -13,   0, -15, -17, -27, -36
        },
        {
             -16, -10,  -3,  10,   8,   2, -11, -28,
              -4,   0,   2,  -3,   4,  -5,   7,  -6,
               3,   6,  17,  22,  19,  22,   9,   6,
               7,   7,  26,  29,  35,  17,   5,  11,
              -1,   7,  25,  35,  20,  17,  -6,  -2,
             -10,  -5,   9,  10,  11,  -4, -11, -15,
             -23, -20, -12,  -5, -10, -18, -26, -37,
             -17, -19,  -7, -13, -15, -11, -20, -16
        },
        {
              12,   4,  23,   9,   8,  17,  16,  14,
              -6, -10,  -9, -11, -24, -14,   5,  -7,
              12,  15,   7,  15,  11,   7,   2,   5,
              18,  13,  20,   6,  13,  14,  12,  20,
              13,  23,  12,   7,   2,   5,  -1,   4,
              -1,   1, -10,  -4, -10, -10,  -8, -10,
              -9, -14,  -7, -10, -18, -19, -15,  -4,
             -18, -11, -12, -18, -23, -22,  -5, -28
        },
        {
             -38,  15,  -2,  27, -48, -52, -80, -44,
              -9,  19,  26,  50,  59,   2,  16, -27,
             -22,  11, -13,  32,  20,  10, -17, -10,
              22,  26,  28,  48,  40,  18,  51,  28,
              -3,  34,  23,  45,  15,   9,   8,  23,
               5, -24,  22,   5,   4,  13,  -3,  17,
             -11, -26, -20, -23, -24, -17, -54, -57,
             -28, -41, -21, -20,   0, -30,  -3,  -4
        },
        {
             -13, -29,  -9,   0,  33,  67,  20,  31,
              16,  10,  27,  18,  33,  57,  53,  66,
              21,  30,  12,  21,  26,  48,  41,  40,
              20,  30,  32,  29,  34,  41,  44,  41,
              12,  -4,  25,  34,  32,  30,  22,  22,
               7,   3,  12,  19,  26,  19,  12,   7,
             -29, -27, -15,  -7,  -4,  -9, -16, -22,
             -42, -45, -27, -17, -33,  -8, -27, -42
        }
    };
    int bishop_pair_mg = 36, bishop_pair_eg = 60;
    int tempo_mg = 33, tempo_eg = 33;
    int mob_n_mg[9] = {  -12,   9,  18,  22,  32,  36,  42,  47,  60 };
    int mob_n_eg[9] = {  -28,   1,  20,  33,  37,  48,  48,  49,  34 };
    int mob_b_mg[14] = {  -12,   4,  15,  22,  28,  32,  36,  36,  37,  47,  56,  69,  52,  49 };
    int mob_b_eg[14] = {  -16,   5,  19,  29,  36,  40,  41,  37,  39,  29,  23,  12,  19,   7 };
    int mob_r_mg[15] = {  -15,  -5,  -3,   3,   3,   7,   8,  12,  20,  21,  27,  34,  34,  34,  45 };
    int mob_r_eg[15] = {   -7,  23,  43,  45,  55,  66,  73,  76,  78,  80,  83,  86,  91,  94,  89 };
    int mob_q_mg[28] = { 
          10,  13,  19,  17,  23,  25,  24,  25,  27,  30,  32,  35,  34,  40,
          45,  51,  54,  72,  79, 106, 118, 132, 141, 161, 167, 173, 170, 169
     };
    int mob_q_eg[28] = { 
         -10,  -6,  -3,   2,   3,  19,  34,  48,  50,  62,  65,  72,  76,  77,
          75,  76,  79,  60,  61,  46,  36,  31,  22,  19,   5,  -2,  -8, -12
     };
    int pawn_doubled_mg = 5, pawn_doubled_eg = -4;
    int pawn_isolated_mg[2] = {  -12, -11 };
    int pawn_isolated_eg[2] = {  -11, -14 };
    int pawn_backward_mg = -6, pawn_backward_eg = -7;
    int pawn_phalanx_mg[6] = {    5,  16,  18,  32,  43,  44 };
    int pawn_phalanx_eg[6] = {   -5,   0,  13,  50, 113, 128 };
    int pawn_connected_mg[6] = {   17,  17,  17,  18,  16,  28 };
    int pawn_connected_eg[6] = {   10,  10,   8,  14,  41,  37 };
    int passed_mg[6] = {   39,  29,  30,  55,  85,  85 };
    int passed_eg[6] = {  -15,  -3,  23,  38,  60,  63 };
    int passed_prot_mg[6] = {    7,   7,  13,  11,  36,  47 };
    int passed_prot_eg[6] = {   -2,  -2,   3,   9,   6,   2 };
    int passed_blk_mg[6] = {    3,   2,  -6, -20, -40, -65 };
    int passed_blk_eg[6] = {  -23,  -4,  -5,   3,  -2, -29 };
    int passed_free_mg[6] = {    9,   5, -13, -33, -51,-117 };
    int passed_free_eg[6] = {   -9,  -2,   8,  41, 111, 182 };
    int passed_king_own_eg = -12;
    int passed_king_enemy_eg = 16;
    int passed_rook_own_mg = 22, passed_rook_own_eg = 24;
    int passed_rook_en_mg  = 39, passed_rook_en_eg  = -68;
    int rook_semi_open_mg = 17, rook_semi_open_eg = 1;
    int rook_open_mg = 56, rook_open_eg = -13;
    int rook_king_file_mg = 20, rook_king_file_eg = -5;
    int rook_7th_mg = -38, rook_7th_eg = 33;
    int rook_connected_mg = 1, rook_connected_eg = 9;
    int knight_outpost_mg[2] = {   12,  32 };
    int knight_outpost_eg[2] = {  -23,  -7 };
    int bishop_outpost_mg[2] = {    4,  34 };
    int bishop_outpost_eg[2] = {  -16, -15 };
    int bad_bishop_mg = -2, bad_bishop_eg = -1;
    int shield_mg[6] = {   22,  11, -23,  13,   4, -21 };
    int shield_eg[6] = {  -16,  -2,  13,  -6,   1,  12 };
    int storm_mg[3] = {   -6,  -7, -21 };
    int storm_eg[3] = {    5,   3,  17 };
    int king_danger_mg[16] = { 
         -13, -13,   2, -17,  10,  -8,   6,   9,
          18,  38,  55,  83, 125, 164, 174, 176
     };
    int king_danger_eg[16] = { 
           4,   4,  -4,  13,  13,  15,  26,  34,
          35,  53,  29,  15,   7,   1,  -1,  -2
     };
    int safe_check_mg[4] = {   88,  14,  91,  26 };
    int safe_check_eg[4] = {   10,  24,   0,  77 };
    int threat_pawn_minor_mg = 74, threat_pawn_minor_eg = 34;
    int threat_pawn_heavy_mg = 78, threat_pawn_heavy_eg = 1;
    int threat_minor_heavy_mg = 53, threat_minor_heavy_eg = -3;
    int threat_rook_queen_mg = 84, threat_rook_queen_eg = -39;
    int threat_hanging_mg = 17, threat_hanging_eg = 34;
    int threat_pawn_push_mg = 17, threat_pawn_push_eg = 17;
    int knight_pawns_mg = 5, knight_pawns_eg = 9;
    int rook_pawns_mg = 9, rook_pawns_eg = 12;
    int space_mg = 0, space_eg = -4;
    int king_weak_sq_mg = 24, king_weak_sq_eg = -7;
    int contact_check_mg[2] = {   12,  -1 };
    int contact_check_eg[2] = {   -4,  12 };
    int trapped_bishop_mg = -193, trapped_bishop_eg = -82;
    int rook_doubled_open_mg = 11, rook_doubled_open_eg = 2;
    int minor_behind_pawn_mg = 7, minor_behind_pawn_eg = 9;
    int candidate_passer_mg[6] = {    6,   4,   7,  10,  16,  16 };
    int candidate_passer_eg[6] = {   -1,   8,  17,  23,  43,  43 };
    int pawn_islands_mg = 1, pawn_islands_eg = 3;
    int unstoppable_passer_mg = 0, unstoppable_passer_eg = 160;

    // Precomputed masks
    Bitboard file_masks[8];
    Bitboard adj_file_masks[8];
    Bitboard passed_masks[2][64];
    Bitboard front_file_masks[2][64];
    Bitboard outpost_masks[2][64];
    Bitboard backward_masks[2][64];
    Bitboard king_zone_masks[2][64];
    Bitboard rank_masks[8];
    Bitboard light_squares = 0x55AA55AA55AA55AAULL;
    Bitboard dark_squares  = 0xAA55AA55AA55AA55ULL;
    int sq_dist[64][64];

    static inline Bitboard pawn_attack_bb(Color c, Bitboard pawns) {
        constexpr Bitboard NOT_A = 0xfefefefefefefefeULL;
        constexpr Bitboard NOT_H = 0x7f7f7f7f7f7f7f7fULL;
        if (c == WHITE) {
            return ((pawns << 7) & NOT_H) | ((pawns << 9) & NOT_A);
        }
        return ((pawns >> 9) & NOT_H) | ((pawns >> 7) & NOT_A);
    }

    static inline Bitboard shift_up(Color c, Bitboard bb) {
        return (c == WHITE) ? (bb << 8) : (bb >> 8);
    }

    static inline int center_manhattan(int sq) {
        int r = sq >> 3, f = sq & 7;
        int dr = std::max(3 - r, r - 4);
        int df = std::max(3 - f, f - 4);
        return dr + df;
    }

    // Per-thread pawn structure hash table (eliminates recomputing static pawn structure).
    struct PawnTTEntry {
        uint64_t key = ~0ULL;
        int mg = 0;
        int eg = 0;
        Bitboard passed[2] = {0, 0};
        Bitboard attacks[2] = {0, 0};
    };
    constexpr size_t PAWN_TT_SIZE = 16384;
    constexpr size_t PAWN_TT_MASK = PAWN_TT_SIZE - 1;
    thread_local PawnTTEntry pawn_tt[PAWN_TT_SIZE];

    void init() {
        for (int r = 0; r < 8; ++r) {
            rank_masks[r] = 0xFFULL << (r * 8);
        }
        for (int f = 0; f < 8; ++f) {
            file_masks[f] = 0x0101010101010101ULL << f;
            adj_file_masks[f] = 0;
            if (f > 0) adj_file_masks[f] |= file_masks[f - 1];
            if (f < 7) adj_file_masks[f] |= file_masks[f + 1];
        }
        for (int a = 0; a < 64; ++a) {
            int ra = a >> 3, fa = a & 7;
            for (int b = 0; b < 64; ++b) {
                int rb = b >> 3, fb = b & 7;
                sq_dist[a][b] = std::max(std::abs(ra - rb), std::abs(fa - fb));
            }
            passed_masks[WHITE][a] = passed_masks[BLACK][a] = 0;
            front_file_masks[WHITE][a] = front_file_masks[BLACK][a] = 0;
            outpost_masks[WHITE][a] = outpost_masks[BLACK][a] = 0;
            backward_masks[WHITE][a] = backward_masks[BLACK][a] = 0;

            for (int rr = ra + 1; rr < 8; ++rr) {
                front_file_masks[WHITE][a] |= (1ULL << (rr * 8 + fa));
                passed_masks[WHITE][a] |= (1ULL << (rr * 8 + fa));
                if (fa > 0) {
                    passed_masks[WHITE][a] |= (1ULL << (rr * 8 + fa - 1));
                    outpost_masks[WHITE][a] |= (1ULL << (rr * 8 + fa - 1));
                }
                if (fa < 7) {
                    passed_masks[WHITE][a] |= (1ULL << (rr * 8 + fa + 1));
                    outpost_masks[WHITE][a] |= (1ULL << (rr * 8 + fa + 1));
                }
            }
            for (int rr = 0; rr < ra; ++rr) {
                front_file_masks[BLACK][a] |= (1ULL << (rr * 8 + fa));
                passed_masks[BLACK][a] |= (1ULL << (rr * 8 + fa));
                if (fa > 0) {
                    passed_masks[BLACK][a] |= (1ULL << (rr * 8 + fa - 1));
                    outpost_masks[BLACK][a] |= (1ULL << (rr * 8 + fa - 1));
                }
                if (fa < 7) {
                    passed_masks[BLACK][a] |= (1ULL << (rr * 8 + fa + 1));
                    outpost_masks[BLACK][a] |= (1ULL << (rr * 8 + fa + 1));
                }
            }
            // Squares behind or level on adjacent files (for backward pawn detection)
            for (int rr = 0; rr <= ra; ++rr) {
                if (fa > 0) backward_masks[WHITE][a] |= (1ULL << (rr * 8 + fa - 1));
                if (fa < 7) backward_masks[WHITE][a] |= (1ULL << (rr * 8 + fa + 1));
            }
            for (int rr = ra; rr < 8; ++rr) {
                if (fa > 0) backward_masks[BLACK][a] |= (1ULL << (rr * 8 + fa - 1));
                if (fa < 7) backward_masks[BLACK][a] |= (1ULL << (rr * 8 + fa + 1));
            }
            king_zone_masks[WHITE][a] = MoveGen::king_attacks[a] | (1ULL << a) | ((MoveGen::king_attacks[a] | (1ULL << a)) << 8);
            king_zone_masks[BLACK][a] = MoveGen::king_attacks[a] | (1ULL << a) | ((MoveGen::king_attacks[a] | (1ULL << a)) >> 8);
        }
        KPK::init();
    }

    void load_default_weights(double mg[P_COUNT], double eg[P_COUNT], double& tempo) {
        std::fill(mg, mg + P_COUNT, 0.0);
        std::fill(eg, eg + P_COUNT, 0.0);
        for (int p = 0; p < 6; ++p) {
            mg[P_PIECE_VAL + p] = mg_val[p];
            eg[P_PIECE_VAL + p] = eg_val[p];
            for (int sq = 0; sq < 64; ++sq) {
                mg[P_PST + p * 64 + sq] = mg_pst[p][sq];
                eg[P_PST + p * 64 + sq] = eg_pst[p][sq];
            }
        }
        mg[P_BISHOP_PAIR] = bishop_pair_mg; eg[P_BISHOP_PAIR] = bishop_pair_eg;
        for (int i = 0; i < 9; ++i)  { mg[P_MOB_N + i] = mob_n_mg[i]; eg[P_MOB_N + i] = mob_n_eg[i]; }
        for (int i = 0; i < 14; ++i) { mg[P_MOB_B + i] = mob_b_mg[i]; eg[P_MOB_B + i] = mob_b_eg[i]; }
        for (int i = 0; i < 15; ++i) { mg[P_MOB_R + i] = mob_r_mg[i]; eg[P_MOB_R + i] = mob_r_eg[i]; }
        for (int i = 0; i < 28; ++i) { mg[P_MOB_Q + i] = mob_q_mg[i]; eg[P_MOB_Q + i] = mob_q_eg[i]; }
        mg[P_PAWN_DOUBLED] = pawn_doubled_mg; eg[P_PAWN_DOUBLED] = pawn_doubled_eg;
        for (int i = 0; i < 2; ++i) { mg[P_PAWN_ISOLATED + i] = pawn_isolated_mg[i]; eg[P_PAWN_ISOLATED + i] = pawn_isolated_eg[i]; }
        mg[P_PAWN_BACKWARD] = pawn_backward_mg; eg[P_PAWN_BACKWARD] = pawn_backward_eg;
        for (int i = 0; i < 6; ++i) {
            mg[P_PAWN_PHALANX + i] = pawn_phalanx_mg[i]; eg[P_PAWN_PHALANX + i] = pawn_phalanx_eg[i];
            mg[P_PAWN_CONNECTED + i] = pawn_connected_mg[i]; eg[P_PAWN_CONNECTED + i] = pawn_connected_eg[i];
            mg[P_PASSED + i] = passed_mg[i]; eg[P_PASSED + i] = passed_eg[i];
            mg[P_PASSED_PROT + i] = passed_prot_mg[i]; eg[P_PASSED_PROT + i] = passed_prot_eg[i];
            mg[P_PASSED_BLOCKED + i] = passed_blk_mg[i]; eg[P_PASSED_BLOCKED + i] = passed_blk_eg[i];
            mg[P_PASSED_FREE + i] = passed_free_mg[i]; eg[P_PASSED_FREE + i] = passed_free_eg[i];
        }
        eg[P_PASSED_KING_OWN] = passed_king_own_eg;
        eg[P_PASSED_KING_ENEMY] = passed_king_enemy_eg;
        mg[P_PASSED_ROOK_OWN] = passed_rook_own_mg; eg[P_PASSED_ROOK_OWN] = passed_rook_own_eg;
        mg[P_PASSED_ROOK_ENEMY] = passed_rook_en_mg; eg[P_PASSED_ROOK_ENEMY] = passed_rook_en_eg;
        mg[P_ROOK_SEMI_OPEN] = rook_semi_open_mg; eg[P_ROOK_SEMI_OPEN] = rook_semi_open_eg;
        mg[P_ROOK_OPEN] = rook_open_mg; eg[P_ROOK_OPEN] = rook_open_eg;
        mg[P_ROOK_KING_FILE] = rook_king_file_mg; eg[P_ROOK_KING_FILE] = rook_king_file_eg;
        mg[P_ROOK_7TH] = rook_7th_mg; eg[P_ROOK_7TH] = rook_7th_eg;
        mg[P_ROOK_CONNECTED] = rook_connected_mg; eg[P_ROOK_CONNECTED] = rook_connected_eg;
        for (int i = 0; i < 2; ++i) {
            mg[P_KNIGHT_OUTPOST + i] = knight_outpost_mg[i]; eg[P_KNIGHT_OUTPOST + i] = knight_outpost_eg[i];
            mg[P_BISHOP_OUTPOST + i] = bishop_outpost_mg[i]; eg[P_BISHOP_OUTPOST + i] = bishop_outpost_eg[i];
        }
        mg[P_BAD_BISHOP] = bad_bishop_mg; eg[P_BAD_BISHOP] = bad_bishop_eg;
        for (int i = 0; i < 6; ++i) { mg[P_SHIELD + i] = shield_mg[i]; eg[P_SHIELD + i] = shield_eg[i]; }
        for (int i = 0; i < 3; ++i) { mg[P_STORM + i] = storm_mg[i]; eg[P_STORM + i] = storm_eg[i]; }
        for (int i = 0; i < 16; ++i) { mg[P_KING_DANGER + i] = king_danger_mg[i]; eg[P_KING_DANGER + i] = king_danger_eg[i]; }
        for (int i = 0; i < 4; ++i) { mg[P_SAFE_CHECK + i] = safe_check_mg[i]; eg[P_SAFE_CHECK + i] = safe_check_eg[i]; }
        mg[P_THREAT_PAWN_MINOR] = threat_pawn_minor_mg; eg[P_THREAT_PAWN_MINOR] = threat_pawn_minor_eg;
        mg[P_THREAT_PAWN_HEAVY] = threat_pawn_heavy_mg; eg[P_THREAT_PAWN_HEAVY] = threat_pawn_heavy_eg;
        mg[P_THREAT_MINOR_HEAVY] = threat_minor_heavy_mg; eg[P_THREAT_MINOR_HEAVY] = threat_minor_heavy_eg;
        mg[P_THREAT_ROOK_QUEEN] = threat_rook_queen_mg; eg[P_THREAT_ROOK_QUEEN] = threat_rook_queen_eg;
        mg[P_THREAT_HANGING] = threat_hanging_mg; eg[P_THREAT_HANGING] = threat_hanging_eg;
        mg[P_THREAT_PAWN_PUSH] = threat_pawn_push_mg; eg[P_THREAT_PAWN_PUSH] = threat_pawn_push_eg;
        mg[P_KNIGHT_PAWNS] = knight_pawns_mg; eg[P_KNIGHT_PAWNS] = knight_pawns_eg;
        mg[P_ROOK_PAWNS] = rook_pawns_mg; eg[P_ROOK_PAWNS] = rook_pawns_eg;
        mg[P_SPACE] = space_mg; eg[P_SPACE] = space_eg;
        mg[P_KING_WEAK_SQ] = king_weak_sq_mg; eg[P_KING_WEAK_SQ] = king_weak_sq_eg;
        for (int i = 0; i < 2; ++i) { mg[P_CONTACT_CHECK + i] = contact_check_mg[i]; eg[P_CONTACT_CHECK + i] = contact_check_eg[i]; }
        mg[P_TRAPPED_BISHOP] = trapped_bishop_mg; eg[P_TRAPPED_BISHOP] = trapped_bishop_eg;
        mg[P_ROOK_DOUBLED_OPEN] = rook_doubled_open_mg; eg[P_ROOK_DOUBLED_OPEN] = rook_doubled_open_eg;
        mg[P_MINOR_BEHIND_PAWN] = minor_behind_pawn_mg; eg[P_MINOR_BEHIND_PAWN] = minor_behind_pawn_eg;
        for (int i = 0; i < 6; ++i) { mg[P_CANDIDATE_PASSER + i] = candidate_passer_mg[i]; eg[P_CANDIDATE_PASSER + i] = candidate_passer_eg[i]; }
        mg[P_PAWN_ISLANDS] = pawn_islands_mg; eg[P_PAWN_ISLANDS] = pawn_islands_eg;
        mg[P_UNSTOPPABLE_PASSER] = unstoppable_passer_mg; eg[P_UNSTOPPABLE_PASSER] = unstoppable_passer_eg;
        tempo = tempo_mg;
    }

    template <bool TRACE>
    int evaluate_impl(const Board& board, EvalTrace* out_trace) {
        // Exact K+P vs K bitbase lookup when only 2 kings + 1 pawn remain.
        if constexpr (!TRACE) {
            if (Bitboards::count_bits(board.all_pieces) == 3 &&
                (board.pieces[WHITE][PAWN] | board.pieces[BLACK][PAWN])) {
                Color stronger = board.pieces[WHITE][PAWN] ? WHITE : BLACK;
                Color weaker = (stronger == WHITE) ? BLACK : WHITE;
                Square wk = board.get_king_square(stronger);
                Square bk = board.get_king_square(weaker);
                Square wp = static_cast<Square>(Bitboards::lsb(board.pieces[stronger][PAWN]));
                Color stm = (board.side_to_move == stronger) ? WHITE : BLACK;
                if (stronger == BLACK) {
                    wk = static_cast<Square>(wk ^ 56);
                    bk = static_cast<Square>(bk ^ 56);
                    wp = static_cast<Square>(wp ^ 56);
                }
                if (!KPK::probe(wk, bk, wp, stm)) {
                    return 0;
                }
                int rel_r = wp >> 3;
                int score = 800 + 25 * rel_r;
                return (board.side_to_move == stronger) ? score : -score;
            }
        }

        int mg = TRACE ? 0 : board.psqt_mg;
        int eg = TRACE ? 0 : board.psqt_eg;
        int phase = TRACE ? 0 : board.phase;
        int coeffs[TRACE ? P_COUNT : 1] = {};

        auto add_term = [&](int idx, int sign, int w_mg, int w_eg, int count = 1) {
            if constexpr (TRACE) {
                coeffs[idx] += sign * count;
            } else {
                mg += sign * count * w_mg;
                eg += sign * count * w_eg;
            }
        };

        Bitboard pawns_bb[2] = { board.pieces[WHITE][PAWN], board.pieces[BLACK][PAWN] };
        Bitboard pawn_atk[2];
        Bitboard passed_bb[2] = { 0, 0 };
        Square king_sq[2] = { board.get_king_square(WHITE), board.get_king_square(BLACK) };
        Bitboard occ = board.all_pieces;

        // --- Pawn Structure (cached in thread-local Pawn TT when not tracing) ---
        bool pawn_hit = false;
        PawnTTEntry* ptt = nullptr;
        if constexpr (!TRACE) {
            ptt = &pawn_tt[board.pawn_hash & PAWN_TT_MASK];
            if (ptt->key == board.pawn_hash) {
                pawn_hit = true;
                mg += ptt->mg;
                eg += ptt->eg;
                passed_bb[WHITE] = ptt->passed[WHITE];
                passed_bb[BLACK] = ptt->passed[BLACK];
                pawn_atk[WHITE] = ptt->attacks[WHITE];
                pawn_atk[BLACK] = ptt->attacks[BLACK];
            }
        }

        if (!pawn_hit) {
            int p_mg_start = mg, p_eg_start = eg;
            pawn_atk[WHITE] = pawn_attack_bb(WHITE, pawns_bb[WHITE]);
            pawn_atk[BLACK] = pawn_attack_bb(BLACK, pawns_bb[BLACK]);

            for (int c = 0; c < 2; ++c) {
                Color us = static_cast<Color>(c);
                Color them = (us == WHITE) ? BLACK : WHITE;
                int sign = (us == WHITE) ? 1 : -1;
                Bitboard our_pawns = pawns_bb[us];
                Bitboard enemy_pawns = pawns_bb[them];
                Bitboard b = our_pawns;

                while (b) {
                    int sq = Bitboards::pop_lsb(b);
                    int r = sq >> 3, f = sq & 7;
                    int rel_r = (us == WHITE) ? r : (7 - r);
                    int r_idx = std::clamp(rel_r - 1, 0, 5);
                    Bitboard sq_bb = 1ULL << sq;

                    // Doubled
                    if (Bitboards::count_bits(our_pawns & file_masks[f]) > 1) {
                        add_term(P_PAWN_DOUBLED, sign, pawn_doubled_mg, pawn_doubled_eg);
                    }
                    // Isolated (extra distinction if on open file)
                    bool isolated = (our_pawns & adj_file_masks[f]) == 0;
                    if (isolated) {
                        bool open = (enemy_pawns & file_masks[f]) == 0;
                        int iso_idx = open ? 1 : 0;
                        add_term(P_PAWN_ISOLATED + iso_idx, sign, pawn_isolated_mg[iso_idx], pawn_isolated_eg[iso_idx]);
                    }
                    // Phalanx & connected (defended by friendly pawn)
                    bool phalanx = (our_pawns & adj_file_masks[f] & rank_masks[r]) != 0;
                    bool defended = (pawn_atk[us] & sq_bb) != 0;
                    if (phalanx) add_term(P_PAWN_PHALANX + r_idx, sign, pawn_phalanx_mg[r_idx], pawn_phalanx_eg[r_idx]);
                    if (defended) add_term(P_PAWN_CONNECTED + r_idx, sign, pawn_connected_mg[r_idx], pawn_connected_eg[r_idx]);
                    // Backward: no friendly pawn behind/level on adj files, and push sq attacked by enemy pawn
                    if (!isolated && !defended && !phalanx && (our_pawns & backward_masks[us][sq]) == 0) {
                        Bitboard push_bb = shift_up(us, sq_bb);
                        if (push_bb & pawn_atk[them]) {
                            add_term(P_PAWN_BACKWARD, sign, pawn_backward_mg, pawn_backward_eg);
                        }
                    }
                    // Foremost passed pawn / candidate passer
                    bool is_front_most = (our_pawns & front_file_masks[us][sq]) == 0;
                    if ((enemy_pawns & passed_masks[us][sq]) == 0 && is_front_most) {
                        passed_bb[us] |= sq_bb;
                    } else if (is_front_most && (enemy_pawns & front_file_masks[us][sq]) == 0) {
                        // Candidate passer: no enemy pawn ahead on same file, friendly levers/support >= enemy sentries
                        Bitboard sentries = enemy_pawns & outpost_masks[us][sq];
                        Bitboard supporters = our_pawns & (backward_masks[us][sq] | (adj_file_masks[f] & rank_masks[r]));
                        if (Bitboards::count_bits(supporters) >= Bitboards::count_bits(sentries)) {
                            add_term(P_CANDIDATE_PASSER + r_idx, sign, candidate_passer_mg[r_idx], candidate_passer_eg[r_idx]);
                        }
                    }
                }
                // Pawn islands count via contiguous occupied file runs
                int file_bits = 0;
                for (int ff = 0; ff < 8; ++ff) {
                    if (our_pawns & file_masks[ff]) file_bits |= (1 << ff);
                }
                int islands = Bitboards::count_bits(static_cast<Bitboard>(file_bits & ~(file_bits >> 1)));
                if (islands > 0) {
                    add_term(P_PAWN_ISLANDS, sign, pawn_islands_mg, pawn_islands_eg, islands);
                }
            }

            if constexpr (!TRACE) {
                ptt->key = board.pawn_hash;
                ptt->mg = mg - p_mg_start;
                ptt->eg = eg - p_eg_start;
                ptt->passed[WHITE] = passed_bb[WHITE];
                ptt->passed[BLACK] = passed_bb[BLACK];
                ptt->attacks[WHITE] = pawn_atk[WHITE];
                ptt->attacks[BLACK] = pawn_atk[BLACK];
            }
        }

        // --- Attacks tracking for king safety & threats ---
        Bitboard atk_by[2][6] = {};
        Bitboard all_atk[2] = { pawn_atk[WHITE], pawn_atk[BLACK] };
        int king_atk_units[2] = { 0, 0 }; // indexed by attacker color

        for (int c = 0; c < 2; ++c) {
            Color us = static_cast<Color>(c);
            Color them = (us == WHITE) ? BLACK : WHITE;
            int sign = (us == WHITE) ? 1 : -1;
            Bitboard mobility_area = ~(board.colors[us] | pawn_atk[them]);
            Bitboard enemy_kzone = (king_sq[them] != NO_SQUARE) ? king_zone_masks[them][king_sq[them]] : 0ULL;

            // Bishop pair
            if (Bitboards::count_bits(board.pieces[us][BISHOP]) >= 2) {
                add_term(P_BISHOP_PAIR, sign, bishop_pair_mg, bishop_pair_eg);
            }

            int total_pawn_adj = Bitboards::count_bits(pawns_bb[WHITE] | pawns_bb[BLACK]) - 10;

            for (int p = 0; p < 6; ++p) {
                Bitboard b = board.pieces[us][p];
                if constexpr (TRACE) {
                    phase += phase_weights[p] * Bitboards::count_bits(b);
                }

                while (b) {
                    int sq = Bitboards::pop_lsb(b);
                    int r = sq >> 3, f = sq & 7;
                    int rel_r = (us == WHITE) ? r : (7 - r);
                    Bitboard sq_bb = 1ULL << sq;

                    if constexpr (TRACE) {
                        int pst_sq = (us == WHITE) ? (sq ^ 56) : sq;
                        add_term(P_PIECE_VAL + p, sign, mg_val[p], eg_val[p]);
                        add_term(P_PST + p * 64 + pst_sq, sign, mg_pst[p][pst_sq], eg_pst[p][pst_sq]);
                    }

                    if (p == KNIGHT) {
                        Bitboard atk = MoveGen::knight_attacks[sq];
                        atk_by[us][KNIGHT] |= atk;
                        all_atk[us] |= atk;
                        int mob = std::min(8, Bitboards::count_bits(atk & mobility_area));
                        add_term(P_MOB_N + mob, sign, mob_n_mg[mob], mob_n_eg[mob]);
                        if (total_pawn_adj != 0) add_term(P_KNIGHT_PAWNS, sign, knight_pawns_mg, knight_pawns_eg, total_pawn_adj);
                        if (atk & enemy_kzone) king_atk_units[us] += 2;

                        if (rel_r >= 3 && rel_r <= 5 && (board.pieces[them][PAWN] & outpost_masks[us][sq]) == 0) {
                            int sup = (pawn_atk[us] & sq_bb) ? 1 : 0;
                            add_term(P_KNIGHT_OUTPOST + sup, sign, knight_outpost_mg[sup], knight_outpost_eg[sup]);
                        }
                        if (rel_r <= 3 && (shift_up(us, sq_bb) & pawns_bb[us])) {
                            add_term(P_MINOR_BEHIND_PAWN, sign, minor_behind_pawn_mg, minor_behind_pawn_eg);
                        }
                    } else if (p == BISHOP) {
                        Bitboard atk = MoveGen::get_bishop_attacks(static_cast<Square>(sq), occ);
                        atk_by[us][BISHOP] |= atk;
                        all_atk[us] |= atk;
                        int mob = std::min(13, Bitboards::count_bits(atk & mobility_area));
                        add_term(P_MOB_B + mob, sign, mob_b_mg[mob], mob_b_eg[mob]);
                        if (atk & enemy_kzone) king_atk_units[us] += 2;

                        if (rel_r >= 3 && rel_r <= 5 && (board.pieces[them][PAWN] & outpost_masks[us][sq]) == 0) {
                            int sup = (pawn_atk[us] & sq_bb) ? 1 : 0;
                            add_term(P_BISHOP_OUTPOST + sup, sign, bishop_outpost_mg[sup], bishop_outpost_eg[sup]);
                        }
                        if (rel_r <= 3 && (shift_up(us, sq_bb) & pawns_bb[us])) {
                            add_term(P_MINOR_BEHIND_PAWN, sign, minor_behind_pawn_mg, minor_behind_pawn_eg);
                        }
                        // Trapped bishop on A7/H7 (or A2/H2 for Black) cut off by defended enemy pawn on B6/G6 (B3/G3)
                        if (rel_r == 6) {
                            if (f == 0) {
                                Square blk = static_cast<Square>((us == WHITE) ? B6 : B3);
                                if (Bitboards::get_bit(pawns_bb[them], blk) && (pawn_atk[them] & (1ULL << blk))) {
                                    add_term(P_TRAPPED_BISHOP, sign, trapped_bishop_mg, trapped_bishop_eg);
                                }
                            } else if (f == 7) {
                                Square blk = static_cast<Square>((us == WHITE) ? G6 : G3);
                                if (Bitboards::get_bit(pawns_bb[them], blk) && (pawn_atk[them] & (1ULL << blk))) {
                                    add_term(P_TRAPPED_BISHOP, sign, trapped_bishop_mg, trapped_bishop_eg);
                                }
                            }
                        }
                        // Bad bishop: own pawns on same square color
                        Bitboard same_color = (sq_bb & light_squares) ? light_squares : dark_squares;
                        int bad_pawns = Bitboards::count_bits(pawns_bb[us] & same_color);
                        if (bad_pawns) add_term(P_BAD_BISHOP, sign, bad_bishop_mg, bad_bishop_eg, bad_pawns);
                    } else if (p == ROOK) {
                        Bitboard atk = MoveGen::get_rook_attacks(static_cast<Square>(sq), occ);
                        atk_by[us][ROOK] |= atk;
                        all_atk[us] |= atk;
                        int mob = std::min(14, Bitboards::count_bits(atk & mobility_area));
                        add_term(P_MOB_R + mob, sign, mob_r_mg[mob], mob_r_eg[mob]);
                        if (total_pawn_adj != 0) add_term(P_ROOK_PAWNS, sign, rook_pawns_mg, rook_pawns_eg, total_pawn_adj);
                        if (atk & enemy_kzone) king_atk_units[us] += 3;

                        if ((pawns_bb[us] & file_masks[f]) == 0) {
                            if ((pawns_bb[them] & file_masks[f]) == 0) {
                                add_term(P_ROOK_OPEN, sign, rook_open_mg, rook_open_eg);
                            } else {
                                add_term(P_ROOK_SEMI_OPEN, sign, rook_semi_open_mg, rook_semi_open_eg);
                            }
                            if (king_sq[them] != NO_SQUARE && std::abs(f - (king_sq[them] & 7)) <= 1) {
                                add_term(P_ROOK_KING_FILE, sign, rook_king_file_mg, rook_king_file_eg);
                            }
                            if (Bitboards::count_bits(board.pieces[us][ROOK] & file_masks[f]) >= 2) {
                                add_term(P_ROOK_DOUBLED_OPEN, sign, rook_doubled_open_mg, rook_doubled_open_eg);
                            }
                        }
                        if (rel_r == 6 && king_sq[them] != NO_SQUARE) {
                            int enemy_kr = king_sq[them] >> 3;
                            bool enemy_k_on_back = (us == WHITE) ? (enemy_kr == 7) : (enemy_kr == 0);
                            bool enemy_p_on_7th = (pawns_bb[them] & rank_masks[r]) != 0;
                            if (enemy_k_on_back || enemy_p_on_7th) {
                                add_term(P_ROOK_7TH, sign, rook_7th_mg, rook_7th_eg);
                            }
                        }
                        if (atk & (board.pieces[us][ROOK] & ~sq_bb)) {
                            add_term(P_ROOK_CONNECTED, sign, rook_connected_mg, rook_connected_eg);
                        }
                    } else if (p == QUEEN) {
                        Bitboard atk = MoveGen::get_queen_attacks(static_cast<Square>(sq), occ);
                        atk_by[us][QUEEN] |= atk;
                        all_atk[us] |= atk;
                        int mob = std::min(27, Bitboards::count_bits(atk & mobility_area));
                        add_term(P_MOB_Q + mob, sign, mob_q_mg[mob], mob_q_eg[mob]);
                        if (atk & enemy_kzone) king_atk_units[us] += 5;
                    } else if (p == KING) {
                        Bitboard atk = MoveGen::king_attacks[sq];
                        atk_by[us][KING] |= atk;
                        all_atk[us] |= atk;
                    }
                }
            }
        }

        // --- Passed Pawns, Space, King Safety, Safe Checks, and Threats ---
        constexpr Bitboard CENTER_FILES = 0x3C3C3C3C3C3C3C3CULL; // C..F
        constexpr Bitboard SPACE_MASK_W = CENTER_FILES & 0x00000000FFFFFF00ULL; // ranks 2..4
        constexpr Bitboard SPACE_MASK_B = CENTER_FILES & 0x00FFFFFF00000000ULL; // ranks 5..7

        for (int c = 0; c < 2; ++c) {
            Color us = static_cast<Color>(c);
            Color them = (us == WHITE) ? BLACK : WHITE;
            int sign = (us == WHITE) ? 1 : -1;
            Bitboard enemy_non_pawn_pieces = board.colors[them] ^ pawns_bb[them] ^ board.pieces[them][KING];

            // Space bonus (ranks 2-4 / 5-7, files C-F, safe from enemy pawns, doubled behind own pawns)
            if (phase >= 8) {
                Bitboard smask = (us == WHITE) ? SPACE_MASK_W : SPACE_MASK_B;
                Bitboard safe_space = smask & ~pawns_bb[us] & ~pawn_atk[them];
                Bitboard behind = pawns_bb[us];
                if (us == WHITE) {
                    behind = (behind >> 8) | (behind >> 16) | (behind >> 24);
                } else {
                    behind = (behind << 8) | (behind << 16) | (behind << 24);
                }
                int space_cnt = Bitboards::count_bits(safe_space) + Bitboards::count_bits(safe_space & behind);
                if (space_cnt) add_term(P_SPACE, sign, space_mg, space_eg, space_cnt);
            }

            // Passed pawns
            Bitboard pb = passed_bb[us];
            while (pb) {
                int sq = Bitboards::pop_lsb(pb);
                int r = sq >> 3, f = sq & 7;
                int rel_r = (us == WHITE) ? r : (7 - r);
                int r_idx = std::clamp(rel_r - 1, 0, 5);
                Bitboard sq_bb = 1ULL << sq;

                add_term(P_PASSED + r_idx, sign, passed_mg[r_idx], passed_eg[r_idx]);
                if (pawn_atk[us] & sq_bb) {
                    add_term(P_PASSED_PROT + r_idx, sign, passed_prot_mg[r_idx], passed_prot_eg[r_idx]);
                }
                Bitboard front_sq = shift_up(us, sq_bb);
                if (front_sq & occ) {
                    add_term(P_PASSED_BLOCKED + r_idx, sign, passed_blk_mg[r_idx], passed_blk_eg[r_idx]);
                } else if (!(front_sq & all_atk[them])) {
                    add_term(P_PASSED_FREE + r_idx, sign, passed_free_mg[r_idx], passed_free_eg[r_idx]);
                }
                if (front_sq && king_sq[us] != NO_SQUARE && king_sq[them] != NO_SQUARE) {
                    int fsq = Bitboards::lsb(front_sq);
                    add_term(P_PASSED_KING_OWN, sign, 0, passed_king_own_eg, sq_dist[king_sq[us]][fsq]);
                    add_term(P_PASSED_KING_ENEMY, sign, 0, passed_king_enemy_eg, sq_dist[king_sq[them]][fsq]);
                }
                // Rule of the square: unstoppable passer when opponent has no pieces
                if (!enemy_non_pawn_pieces && king_sq[them] != NO_SQUARE) {
                    int promo_sq = (us == WHITE) ? (56 + f) : f;
                    int pawn_dist = (us == WHITE) ? (7 - r) : r;
                    if (rel_r == 1) pawn_dist -= 1; // double push still available
                    int enemy_k_dist = sq_dist[king_sq[them]][promo_sq] - ((board.side_to_move == them) ? 1 : 0);
                    if (pawn_dist < enemy_k_dist && (front_file_masks[us][sq] & board.colors[us]) == 0) {
                        add_term(P_UNSTOPPABLE_PASSER, sign, unstoppable_passer_mg, unstoppable_passer_eg);
                    }
                }
                // Rook behind passer
                Bitboard behind = (us == WHITE) ? front_file_masks[BLACK][sq] : front_file_masks[WHITE][sq];
                if (behind & board.pieces[us][ROOK]) {
                    add_term(P_PASSED_ROOK_OWN, sign, passed_rook_own_mg, passed_rook_own_eg);
                }
                if (behind & board.pieces[them][ROOK]) {
                    add_term(P_PASSED_ROOK_ENEMY, sign, passed_rook_en_mg, passed_rook_en_eg);
                }
            }

            // King Safety: Pawn shield & Pawn storm
            if (king_sq[us] != NO_SQUARE) {
                int kr = king_sq[us] >> 3;
                int kf = king_sq[us] & 7;
                bool on_home = (us == WHITE) ? (kr <= 1) : (kr >= 6);
                Bitboard r2 = (us == WHITE) ? rank_masks[1] : rank_masks[6];
                Bitboard r3 = (us == WHITE) ? rank_masks[2] : rank_masks[5];

                if (on_home) {
                    for (int df = -1; df <= 1; ++df) {
                        int ff = kf + df;
                        if (ff < 0 || ff > 7) continue;
                        int base = (df == 0) ? 0 : 3;
                        Bitboard fp = pawns_bb[us] & file_masks[ff];
                        if (fp & r2) add_term(P_SHIELD + base + 0, sign, shield_mg[base + 0], shield_eg[base + 0]);
                        else if (fp & r3) add_term(P_SHIELD + base + 1, sign, shield_mg[base + 1], shield_eg[base + 1]);
                        else if (!fp) add_term(P_SHIELD + base + 2, sign, shield_mg[base + 2], shield_eg[base + 2]);

                        // Enemy pawn storm on king/adjacent files
                        Bitboard ep = pawns_bb[them] & file_masks[ff];
                        while (ep) {
                            int esq = Bitboards::pop_lsb(ep);
                            int er = (them == WHITE) ? (esq >> 3) : (7 - (esq >> 3));
                            if (er == 3) add_term(P_STORM + 0, sign, storm_mg[0], storm_eg[0]);
                            else if (er == 4) add_term(P_STORM + 1, sign, storm_mg[1], storm_eg[1]);
                            else if (er == 5) add_term(P_STORM + 2, sign, storm_mg[2], storm_eg[2]);
                        }
                    }
                }
            }

            // King-ring danger curve, weak squares, safe checks & contact checks
            int units = std::min(15, king_atk_units[us]);
            if (!board.pieces[us][QUEEN]) units /= 2;
            if (units > 0) {
                add_term(P_KING_DANGER + units, sign, king_danger_mg[units], king_danger_eg[units]);
            }
            if (king_sq[them] != NO_SQUARE) {
                Square ek = king_sq[them];
                Bitboard enemy_non_king_def = pawn_atk[them] | atk_by[them][KNIGHT] | atk_by[them][BISHOP] | atk_by[them][ROOK] | atk_by[them][QUEEN];
                Bitboard weak_kzone = king_zone_masks[them][ek] & all_atk[us] & ~enemy_non_king_def & ~board.colors[us];
                int weak_cnt = Bitboards::count_bits(weak_kzone);
                if (weak_cnt > 0) {
                    add_term(P_KING_WEAK_SQ, sign, king_weak_sq_mg, king_weak_sq_eg, weak_cnt);
                }

                Bitboard safe = ~(board.colors[us] | all_atk[them]);
                Bitboard b_chk = MoveGen::get_bishop_attacks(ek, occ);
                Bitboard r_chk = MoveGen::get_rook_attacks(ek, occ);
                if (atk_by[us][KNIGHT] & MoveGen::knight_attacks[ek] & safe) add_term(P_SAFE_CHECK + 0, sign, safe_check_mg[0], safe_check_eg[0]);
                if (atk_by[us][BISHOP] & b_chk & safe) add_term(P_SAFE_CHECK + 1, sign, safe_check_mg[1], safe_check_eg[1]);
                if (atk_by[us][ROOK]   & r_chk & safe) add_term(P_SAFE_CHECK + 2, sign, safe_check_mg[2], safe_check_eg[2]);
                if (atk_by[us][QUEEN]  & (b_chk | r_chk) & safe) add_term(P_SAFE_CHECK + 3, sign, safe_check_mg[3], safe_check_eg[3]);

                // Contact checks supported by another piece (adjacent to enemy king)
                Bitboard ek_ring = MoveGen::king_attacks[ek] & ~board.colors[us];
                Bitboard support = pawn_atk[us] | atk_by[us][KNIGHT] | atk_by[us][BISHOP] | atk_by[us][ROOK] | atk_by[us][QUEEN];
                Bitboard r_contact = atk_by[us][ROOK] & ek_ring & ~enemy_non_king_def & support;
                Bitboard q_contact = atk_by[us][QUEEN] & ek_ring & ~enemy_non_king_def & support;
                if (r_contact) add_term(P_CONTACT_CHECK + 0, sign, contact_check_mg[0], contact_check_eg[0]);
                if (q_contact) add_term(P_CONTACT_CHECK + 1, sign, contact_check_mg[1], contact_check_eg[1]);
            }

            // Threats
            Bitboard enemy_minors = board.pieces[them][KNIGHT] | board.pieces[them][BISHOP];
            Bitboard enemy_heavies = board.pieces[them][ROOK] | board.pieces[them][QUEEN];
            Bitboard minor_atk = atk_by[us][KNIGHT] | atk_by[us][BISHOP];

            int pm = Bitboards::count_bits(pawn_atk[us] & enemy_minors);
            int ph = Bitboards::count_bits(pawn_atk[us] & enemy_heavies);
            int mh = Bitboards::count_bits(minor_atk & enemy_heavies);
            int rq = Bitboards::count_bits(atk_by[us][ROOK] & board.pieces[them][QUEEN]);
            Bitboard hanging = (board.colors[them] ^ pawns_bb[them]) & all_atk[us] & ~all_atk[them];
            int hanging_cnt = Bitboards::count_bits(hanging);

            if (pm) add_term(P_THREAT_PAWN_MINOR, sign, threat_pawn_minor_mg, threat_pawn_minor_eg, pm);
            if (ph) add_term(P_THREAT_PAWN_HEAVY, sign, threat_pawn_heavy_mg, threat_pawn_heavy_eg, ph);
            if (mh) add_term(P_THREAT_MINOR_HEAVY, sign, threat_minor_heavy_mg, threat_minor_heavy_eg, mh);
            if (rq) add_term(P_THREAT_ROOK_QUEEN, sign, threat_rook_queen_mg, threat_rook_queen_eg, rq);
            if (hanging_cnt) add_term(P_THREAT_HANGING, sign, threat_hanging_mg, threat_hanging_eg, hanging_cnt);

            // Safe pawn push attacking enemy minor
            Bitboard pushes = shift_up(us, pawns_bb[us]) & ~occ;
            pushes |= shift_up(us, pushes & ((us == WHITE) ? rank_masks[2] : rank_masks[5])) & ~occ;
            pushes &= ~pawn_atk[them] & (all_atk[us] | ~all_atk[them]);
            int pp = Bitboards::count_bits(pawn_attack_bb(us, pushes) & enemy_minors);
            if (pp) add_term(P_THREAT_PAWN_PUSH, sign, threat_pawn_push_mg, threat_pawn_push_eg, pp);
        }

        if (phase > 24) phase = 24;

        if constexpr (TRACE) {
            out_trace->terms.clear();
            for (int i = 0; i < P_COUNT; ++i) {
                if (coeffs[i] != 0) {
                    out_trace->terms.push_back({static_cast<uint16_t>(i), static_cast<int16_t>(coeffs[i])});
                }
            }
            out_trace->phase = phase;
            out_trace->side_sign = (board.side_to_move == WHITE) ? 1 : -1;
            return 0;
        } else {
            int eval = (mg * phase + eg * (24 - phase)) / 24;

            // Rich Endgame Scaling Factor (0..128)
            int scale = 128;
            Color stronger = (eval >= 0) ? WHITE : BLACK;
            Color weaker = (stronger == WHITE) ? BLACK : WHITE;
            int s_pawns = Bitboards::count_bits(pawns_bb[stronger]);
            int wb = Bitboards::count_bits(board.pieces[WHITE][BISHOP]);
            int bb = Bitboards::count_bits(board.pieces[BLACK][BISHOP]);

            // Opposite-colored bishops
            if (wb == 1 && bb == 1 &&
                !board.pieces[WHITE][QUEEN] && !board.pieces[BLACK][QUEEN] &&
                !board.pieces[WHITE][KNIGHT] && !board.pieces[BLACK][KNIGHT]) {
                bool w_light = (board.pieces[WHITE][BISHOP] & light_squares) != 0;
                bool b_light = (board.pieces[BLACK][BISHOP] & light_squares) != 0;
                if (w_light != b_light) {
                    if (!board.pieces[WHITE][ROOK] && !board.pieces[BLACK][ROOK]) {
                        scale = std::min(scale, 64);
                    } else {
                        scale = std::min(scale, 96);
                    }
                }
            }

            // Winning side has no pawns: very hard to win without large material advantage
            if (s_pawns == 0 && std::abs(eval) > 0) {
                int s_mat = 320 * (Bitboards::count_bits(board.pieces[stronger][KNIGHT]) + Bitboards::count_bits(board.pieces[stronger][BISHOP]))
                          + 500 * Bitboards::count_bits(board.pieces[stronger][ROOK])
                          + 900 * Bitboards::count_bits(board.pieces[stronger][QUEEN]);
                int w_mat = 320 * (Bitboards::count_bits(board.pieces[weaker][KNIGHT]) + Bitboards::count_bits(board.pieces[weaker][BISHOP]))
                          + 500 * Bitboards::count_bits(board.pieces[weaker][ROOK])
                          + 900 * Bitboards::count_bits(board.pieces[weaker][QUEEN]);
                bool bare_enemy = (w_mat == 0 && !pawns_bb[weaker]);
                bool mating_minors = (Bitboards::count_bits(board.pieces[stronger][BISHOP]) >= 2) ||
                                     (board.pieces[stronger][BISHOP] && board.pieces[stronger][KNIGHT]);
                if (!bare_enemy || !mating_minors) {
                    if (s_mat - w_mat <= 350) {
                        scale = std::min(scale, 16);
                    } else if (s_mat - w_mat <= 550 && w_mat >= 320) {
                        scale = std::min(scale, 48);
                    }
                }
            }

            // Wrong-colored bishop + rook pawn(s) vs bare king
            if (s_pawns > 0 && board.colors[weaker] == board.pieces[weaker][KING] &&
                !board.pieces[stronger][QUEEN] && !board.pieces[stronger][ROOK] && !board.pieces[stronger][KNIGHT] &&
                Bitboards::count_bits(board.pieces[stronger][BISHOP]) == 1 && king_sq[weaker] != NO_SQUARE) {
                bool on_a = (pawns_bb[stronger] & ~file_masks[0]) == 0;
                bool on_h = (pawns_bb[stronger] & ~file_masks[7]) == 0;
                if (on_a || on_h) {
                    int corner = (stronger == WHITE) ? (on_a ? A8 : H8) : (on_a ? A1 : H1);
                    bool corner_light = ((1ULL << corner) & light_squares) != 0;
                    bool b_light = (board.pieces[stronger][BISHOP] & light_squares) != 0;
                    if (corner_light != b_light && sq_dist[king_sq[weaker]][corner] <= 1) {
                        scale = 0;
                    }
                }
            }

            if (scale != 128) eval = (eval * scale) / 128;

            // Mop-up bonus for lone enemy king when clearly winning
            if (king_sq[WHITE] != NO_SQUARE && king_sq[BLACK] != NO_SQUARE) {
                if (eval > 400 && board.colors[BLACK] == board.pieces[BLACK][KING]) {
                    eval += 5 * center_manhattan(king_sq[BLACK]) + 2 * (14 - sq_dist[king_sq[WHITE]][king_sq[BLACK]]);
                } else if (eval < -400 && board.colors[WHITE] == board.pieces[WHITE][KING]) {
                    eval -= 5 * center_manhattan(king_sq[WHITE]) + 2 * (14 - sq_dist[king_sq[WHITE]][king_sq[BLACK]]);
                }
            }

            int tempo = (tempo_mg * phase + tempo_eg * (24 - phase)) / 24;
            return ((board.side_to_move == WHITE) ? eval : -eval) + tempo;
        }
    }

    int evaluate(const Board& board) {
        return evaluate_impl<false>(board, nullptr);
    }

    void trace(const Board& board, EvalTrace& out) {
        evaluate_impl<true>(board, &out);
    }
}
