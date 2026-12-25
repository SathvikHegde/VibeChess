#include "kpk.h"
#include "movegen.h"
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace KPK {
    // Only files A..D (0..3) are stored by horizontal mirroring; ranks 2..7 (6 values: 0..5).
    // State index: ((pawn_file * 6 + (pawn_rank - 1)) * 2 + stm) * 4096 + wk * 64 + bk
    // Total states: 4 * 6 * 2 * 64 * 64 = 196,608 states.
    enum Result : uint8_t {
        UNKNOWN = 0,
        INVALID = 1,
        DRAW    = 2,
        WIN     = 4
    };

    constexpr int NUM_STATES = 2 * 24 * 64 * 64; // 196,608
    static uint8_t table[NUM_STATES];

    static inline int index_of(Color stm, Square wk, Square bk, Square wp) {
        int pf = wp & 7;
        int pr = wp >> 3; // 1..6
        if (pf >= 4) {
            wk = static_cast<Square>(wk ^ 7);
            bk = static_cast<Square>(bk ^ 7);
            wp = static_cast<Square>(wp ^ 7);
            pf = wp & 7;
        }
        return (((pf * 6 + (pr - 1)) * 2 + static_cast<int>(stm)) * 64 + static_cast<int>(wk)) * 64 + static_cast<int>(bk);
    }

    static inline bool adjacent(int a, int b) {
        return std::max(std::abs((a >> 3) - (b >> 3)), std::abs((a & 7) - (b & 7))) <= 1;
    }

    static inline bool pawn_attacks_sq(int wp, int sq) {
        int pr = wp >> 3, pf = wp & 7;
        int sr = sq >> 3, sf = sq & 7;
        return (sr == pr + 1) && (std::abs(sf - pf) == 1);
    }

    static inline uint8_t classify_initial(int stm, int wk, int bk, int wp) {
        // Overlapping pieces or adjacent kings are illegal.
        if (wk == bk || wk == wp || bk == wp || adjacent(wk, bk)) return INVALID;
        // White to move with Black king in check by pawn is illegal.
        if (stm == WHITE && pawn_attacks_sq(wp, bk)) return INVALID;

        int pr = wp >> 3, pf = wp & 7;
        if (stm == WHITE) {
            // Immediate pawn promotion on rank 8 (without BK attacking promo square undefended by WK).
            if (pr == 6) {
                int promo = wp + 8;
                if (promo != wk && promo != bk && (!adjacent(bk, promo) || adjacent(wk, promo))) {
                    return WIN;
                }
            }
        } else {
            // Black king can capture undefended pawn.
            if (adjacent(bk, wp) && !adjacent(wk, wp)) {
                return DRAW;
            }
            // Stalemate check: Black king has no legal moves.
            bool has_move = false;
            Bitboard bmoves = MoveGen::king_attacks[bk];
            while (bmoves) {
                int nbk = Bitboards::pop_lsb(bmoves);
                if (!adjacent(nbk, wk) && !pawn_attacks_sq(wp, nbk)) {
                    has_move = true;
                    break;
                }
            }
            if (!has_move) return DRAW;
        }
        (void)pf;
        return UNKNOWN;
    }

    void init() {
        std::memset(table, UNKNOWN, sizeof(table));

        for (int pf = 0; pf < 4; ++pf) {
            for (int pr = 1; pr <= 6; ++pr) {
                int wp = pr * 8 + pf;
                for (int stm = 0; stm < 2; ++stm) {
                    for (int wk = 0; wk < 64; ++wk) {
                        for (int bk = 0; bk < 64; ++bk) {
                            int idx = (((pf * 6 + (pr - 1)) * 2 + stm) * 64 + wk) * 64 + bk;
                            table[idx] = classify_initial(stm, wk, bk, wp);
                        }
                    }
                }
            }
        }

        // Fixed-point retrograde iteration (converges in ~25 passes, < 2 ms).
        bool changed = true;
        while (changed) {
            changed = false;
            for (int pf = 0; pf < 4; ++pf) {
                for (int pr = 1; pr <= 6; ++pr) {
                    int wp = pr * 8 + pf;
                    for (int stm = 0; stm < 2; ++stm) {
                        for (int wk = 0; wk < 64; ++wk) {
                            for (int bk = 0; bk < 64; ++bk) {
                                int idx = (((pf * 6 + (pr - 1)) * 2 + stm) * 64 + wk) * 64 + bk;
                                if (table[idx] != UNKNOWN) continue;

                                if (stm == WHITE) {
                                    uint8_t best = DRAW;
                                    // Try White king moves
                                    Bitboard wmoves = MoveGen::king_attacks[wk];
                                    while (wmoves) {
                                        int nwk = Bitboards::pop_lsb(wmoves);
                                        if (nwk == wp || nwk == bk || adjacent(nwk, bk)) continue;
                                        uint8_t r = table[index_of(BLACK, static_cast<Square>(nwk), static_cast<Square>(bk), static_cast<Square>(wp))];
                                        if (r == WIN) { best = WIN; break; }
                                        if (r == UNKNOWN) best = UNKNOWN;
                                    }
                                    // Try pawn single push (if not promoting, handled in initial)
                                    if (best != WIN && pr < 6) {
                                        int nwp = wp + 8;
                                        if (nwp != wk && nwp != bk) {
                                            uint8_t r = table[index_of(BLACK, static_cast<Square>(wk), static_cast<Square>(bk), static_cast<Square>(nwp))];
                                            if (r == WIN) best = WIN;
                                            else if (r == UNKNOWN && best == DRAW) best = UNKNOWN;
                                        }
                                        // Try pawn double push from rank 2 (pr == 1)
                                        if (best != WIN && pr == 1) {
                                            int nwp2 = wp + 16;
                                            if (nwp != wk && nwp != bk && nwp2 != wk && nwp2 != bk) {
                                                uint8_t r = table[index_of(BLACK, static_cast<Square>(wk), static_cast<Square>(bk), static_cast<Square>(nwp2))];
                                                if (r == WIN) best = WIN;
                                                else if (r == UNKNOWN && best == DRAW) best = UNKNOWN;
                                            }
                                        }
                                    }
                                    if (best != UNKNOWN) {
                                        table[idx] = best;
                                        changed = true;
                                    }
                                } else {
                                    uint8_t best = WIN;
                                    Bitboard bmoves = MoveGen::king_attacks[bk];
                                    while (bmoves) {
                                        int nbk = Bitboards::pop_lsb(bmoves);
                                        if (nbk == wk || adjacent(nbk, wk) || pawn_attacks_sq(wp, nbk)) continue;
                                        if (nbk == wp) { best = DRAW; break; } // Legal pawn capture
                                        uint8_t r = table[index_of(WHITE, static_cast<Square>(wk), static_cast<Square>(nbk), static_cast<Square>(wp))];
                                        if (r == DRAW) { best = DRAW; break; }
                                        if (r == UNKNOWN) best = UNKNOWN;
                                    }
                                    if (best != UNKNOWN) {
                                        table[idx] = best;
                                        changed = true;
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
        // Any unresolved cyclic states are theoretical draws.
        for (int i = 0; i < NUM_STATES; ++i) {
            if (table[i] == UNKNOWN) table[i] = DRAW;
        }
    }

    bool probe(Square wk, Square bk, Square wp, Color stm) {
        int pr = wp >> 3;
        if (pr < 1 || pr > 6) return false;
        return table[index_of(stm, wk, bk, wp)] == WIN;
    }
}
