#pragma once
#include "board.h"
#include <cstdint>
#include <vector>

namespace Eval {
    // Linear parameter indices for pure classical tapered HCE (mg & eg weights).
    enum ParamOffset {
        P_PIECE_VAL = 0,                                  // 6 (P..K, K unused)
        P_PST       = P_PIECE_VAL + 6,                    // 6 * 64 = 384
        P_BISHOP_PAIR = P_PST + 384,                      // 1
        P_MOB_N     = P_BISHOP_PAIR + 1,                  // 9  (0..8)
        P_MOB_B     = P_MOB_N + 9,                        // 14 (0..13)
        P_MOB_R     = P_MOB_B + 14,                       // 15 (0..14)
        P_MOB_Q     = P_MOB_R + 15,                       // 28 (0..27)
        P_PAWN_DOUBLED = P_MOB_Q + 28,                    // 1
        P_PAWN_ISOLATED = P_PAWN_DOUBLED + 1,             // 2  (closed, open file)
        P_PAWN_BACKWARD = P_PAWN_ISOLATED + 2,            // 1
        P_PAWN_PHALANX  = P_PAWN_BACKWARD + 1,            // 6  (rel rank 1..6)
        P_PAWN_CONNECTED = P_PAWN_PHALANX + 6,            // 6  (rel rank 1..6)
        P_PASSED    = P_PAWN_CONNECTED + 6,               // 6  (rel rank 1..6)
        P_PASSED_PROT = P_PASSED + 6,                     // 6  (rel rank 1..6)
        P_PASSED_BLOCKED = P_PASSED_PROT + 6,             // 6  (rel rank 1..6)
        P_PASSED_FREE = P_PASSED_BLOCKED + 6,             // 6  (rel rank 1..6)
        P_PASSED_KING_OWN = P_PASSED_FREE + 6,            // 1  (dist * -1 in eg)
        P_PASSED_KING_ENEMY = P_PASSED_KING_OWN + 1,      // 1  (dist in eg)
        P_PASSED_ROOK_OWN = P_PASSED_KING_ENEMY + 1,      // 1
        P_PASSED_ROOK_ENEMY = P_PASSED_ROOK_OWN + 1,      // 1
        P_ROOK_SEMI_OPEN = P_PASSED_ROOK_ENEMY + 1,       // 1
        P_ROOK_OPEN = P_ROOK_SEMI_OPEN + 1,               // 1
        P_ROOK_KING_FILE = P_ROOK_OPEN + 1,               // 1
        P_ROOK_7TH  = P_ROOK_KING_FILE + 1,               // 1
        P_ROOK_CONNECTED = P_ROOK_7TH + 1,                // 1
        P_KNIGHT_OUTPOST = P_ROOK_CONNECTED + 1,          // 2  (unattacked, +supported)
        P_BISHOP_OUTPOST = P_KNIGHT_OUTPOST + 2,          // 2  (unattacked, +supported)
        P_BAD_BISHOP = P_BISHOP_OUTPOST + 2,              // 1
        P_SHIELD    = P_BAD_BISHOP + 1,                   // 6  (kf r2, kf r3, kf open, adj r2, adj r3, adj open)
        P_STORM     = P_SHIELD + 6,                       // 3  (rel rank 3, 4, 5)
        P_KING_DANGER = P_STORM + 3,                      // 16 (units 0..15)
        P_SAFE_CHECK = P_KING_DANGER + 16,                // 4  (N, B, R, Q)
        P_THREAT_PAWN_MINOR = P_SAFE_CHECK + 4,           // 1
        P_THREAT_PAWN_HEAVY = P_THREAT_PAWN_MINOR + 1,    // 1
        P_THREAT_MINOR_HEAVY = P_THREAT_PAWN_HEAVY + 1,   // 1
        P_THREAT_ROOK_QUEEN = P_THREAT_MINOR_HEAVY + 1,   // 1
        P_THREAT_HANGING = P_THREAT_ROOK_QUEEN + 1,       // 1
        P_THREAT_PAWN_PUSH = P_THREAT_HANGING + 1,        // 1
        P_KNIGHT_PAWNS = P_THREAT_PAWN_PUSH + 1,          // 1  (per own pawn - 5)
        P_ROOK_PAWNS = P_KNIGHT_PAWNS + 1,                // 1  (per own pawn - 5)
        P_SPACE = P_ROOK_PAWNS + 1,                       // 1  (safe central squares + behind own pawn)
        P_KING_WEAK_SQ = P_SPACE + 1,                     // 1  (weak squares in enemy king zone)
        P_CONTACT_CHECK = P_KING_WEAK_SQ + 1,             // 2  (R, Q safe contact checks)
        P_TRAPPED_BISHOP = P_CONTACT_CHECK + 2,           // 1
        P_ROOK_DOUBLED_OPEN = P_TRAPPED_BISHOP + 1,       // 1
        P_MINOR_BEHIND_PAWN = P_ROOK_DOUBLED_OPEN + 1,    // 1
        P_CANDIDATE_PASSER = P_MINOR_BEHIND_PAWN + 1,     // 6  (rel rank 1..6)
        P_PAWN_ISLANDS = P_CANDIDATE_PASSER + 6,          // 1
        P_UNSTOPPABLE_PASSER = P_PAWN_ISLANDS + 1,        // 1
        P_COUNT     = P_UNSTOPPABLE_PASSER + 1
    };

    struct TraceTerm {
        uint16_t idx;
        int16_t coeff; // white_count - black_count
    };

    struct EvalTrace {
        std::vector<TraceTerm> terms;
        int phase = 0;
        int side_sign = 1; // +1 if WHITE to move, -1 if BLACK
    };

    // Precomputes pawn/king/outpost/distance bitboard masks (call once before spawning threads).
    void init();

    // Returns static evaluation from side-to-move perspective (NegaMax format).
    int evaluate(const Board& board);

    // Extracts exact sparse linear feature vector (white perspective) for Texel tuning.
    void trace(const Board& board, EvalTrace& out);

    // Loads tuned parameters (used by tuner / experiments).
    void load_default_weights(double mg[P_COUNT], double eg[P_COUNT], double& tempo);

    extern const int piece_values[6];
    extern const int phase_weights[6];
    extern int mg_val[6];
    extern int eg_val[6];
    extern int mg_pst[6][64];
    extern int eg_pst[6][64];
    extern Bitboard passed_masks[2][64];

    inline bool is_passed_pawn(const Board& board, Square sq, Color us) {
        Color them = (us == WHITE) ? BLACK : WHITE;
        return (board.pieces[them][PAWN] & passed_masks[us][sq]) == 0;
    }
}
