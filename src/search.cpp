#include "search.h"
#include "evaluate.h"
#include "movegen.h"
#include "tt.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <sstream>
#include <thread>
#include <vector>

namespace Search {

    const int INF = 32000;
    const int MAX_PLY = 128;
    constexpr int MATE_SCORE_BOUND = 31000;
    constexpr int MAX_HISTORY = 16384;
    constexpr int MAX_CORR_HIST = 16384;
    constexpr int CORR_MASK = MAX_CORR_HIST - 1;
    constexpr int MAX_POS_HISTORY = 1024;
    constexpr int MAX_EXTENSIONS = 16;

    int NUMBER_OF_THREADS = 1;

    std::atomic<long long> end_time_ms{0};
    std::atomic<long long> global_node_limit{-1};
    std::atomic<bool> stop_flag{false};
    std::atomic<long long> global_nodes{0};

    std::vector<uint64_t> root_game_history;

    int lmr_table[MAX_PLY][64];
    bool lmr_initialized = false;

    static void init_lmr() {
        if (lmr_initialized) return;
        for (int d = 0; d < MAX_PLY; ++d) {
            for (int m = 0; m < 64; ++m) {
                if (d == 0 || m == 0) lmr_table[d][m] = 0;
                else lmr_table[d][m] = std::max(0, static_cast<int>(0.77 + std::log(d) * std::log(m) / 2.36));
            }
        }
        lmr_initialized = true;
    }

    thread_local int my_thread_id = 0;
    thread_local long long local_nodes = 0;
    thread_local long long reported_nodes = 0;

    thread_local Move killer_moves[MAX_PLY][2];
    thread_local int16_t history[2][64][64];
    thread_local int16_t cap_history[12][64][6];
    thread_local Move countermoves[2][64][64];
    thread_local int16_t cont_history[12][64][12][64];
    thread_local int corr_history_pawn[2][MAX_CORR_HIST];
    thread_local int corr_history_minor[2][MAX_CORR_HIST];

    thread_local Move pv_table[MAX_PLY][MAX_PLY];
    thread_local int pv_length[MAX_PLY];
    thread_local int static_eval_stack[MAX_PLY];
    thread_local bool in_check_stack[MAX_PLY];
    thread_local int prev_piece_stack[MAX_PLY];
    thread_local int prev_to_stack[MAX_PLY];
    thread_local Move prev_move_stack[MAX_PLY];
    thread_local uint64_t pos_history[MAX_POS_HISTORY];
    thread_local int base_hist_len = 0;
    thread_local bool search_silent = false;

    static inline int piece_index(Color c, PieceType pt) {
        return static_cast<int>(c) * 6 + static_cast<int>(pt);
    }

    long long current_time_ms() {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()
        ).count();
    }

    void stop() {
        stop_flag.store(true, std::memory_order_relaxed);
    }

    void set_position_history(const std::vector<uint64_t>& hashes) {
        root_game_history = hashes;
    }

    inline void flush_nodes() {
        long long delta = local_nodes - reported_nodes;
        if (delta > 0) {
            global_nodes.fetch_add(delta, std::memory_order_relaxed);
            reported_nodes = local_nodes;
        }
    }

    inline void count_node_and_check_limits() {
        ++local_nodes;
        if ((local_nodes & 1023) == 0) {
            flush_nodes();
            if (my_thread_id == 0) {
                long long deadline = end_time_ms.load(std::memory_order_relaxed);
                if (deadline > 0 && current_time_ms() >= deadline) {
                    stop_flag.store(true, std::memory_order_relaxed);
                }
                long long limit = global_node_limit.load(std::memory_order_relaxed);
                if (limit > 0 && global_nodes.load(std::memory_order_relaxed) >= limit) {
                    stop_flag.store(true, std::memory_order_relaxed);
                }
            }
        }
    }

    inline bool should_stop() {
        return stop_flag.load(std::memory_order_relaxed);
    }

    inline bool is_repetition(const Board& board, int ply) {
        int idx = base_hist_len - 1 + ply;
        if (idx < 2 || idx >= MAX_POS_HISTORY) return false;
        int earliest = std::max(0, idx - board.half_move_clock);
        for (int i = idx - 2; i >= earliest; i -= 2) {
            if (pos_history[i] == board.hash) {
                return true;
            }
        }
        return false;
    }

    inline bool is_advanced_passed_pawn_push(const Board& board, const Move& m, Color us, PieceType moved_pt) {
        if (moved_pt != PAWN) return false;
        int to_rank = Types::rank_of(m.to());
        bool advanced = (us == WHITE) ? (to_rank >= 4) : (to_rank <= 3);
        return advanced && Eval::is_passed_pawn(board, m.to(), us);
    }

    inline int adjust_eval_with_corr(const Board& board, int raw_eval) {
        int cp = corr_history_pawn[board.side_to_move][board.pawn_hash & CORR_MASK];
        int cm = corr_history_minor[board.side_to_move][board.minor_hash & CORR_MASK];
        int corr = (cp + cm) / 512;
        return std::clamp(raw_eval + corr, -MATE_SCORE_BOUND + 1, MATE_SCORE_BOUND - 1);
    }

    inline void update_corr_slot(int& entry, int depth, int diff) {
        int scaled = std::clamp(diff * 256, -MAX_HISTORY, MAX_HISTORY);
        int weight = std::min(depth * depth + 2 * depth + 1, 128);
        entry = std::clamp((entry * (256 - weight) + scaled * weight) / 256, -80 * 256, 80 * 256);
    }

    inline void update_corr_history(const Board& board, int depth, int diff) {
        update_corr_slot(corr_history_pawn[board.side_to_move][board.pawn_hash & CORR_MASK], depth, diff);
        update_corr_slot(corr_history_minor[board.side_to_move][board.minor_hash & CORR_MASK], depth, diff);
    }

    inline void update_hist_entry(int16_t& entry, int bonus) {
        int clamped = std::clamp(bonus, -MAX_HISTORY, MAX_HISTORY);
        int val = entry + clamped - (static_cast<int>(entry) * std::abs(clamped)) / MAX_HISTORY;
        entry = static_cast<int16_t>(std::clamp(val, -MAX_HISTORY, MAX_HISTORY));
    }

    inline void update_quiet_histories(Color us, const Move& m, PieceType moved_pt, int ply, int bonus) {
        update_hist_entry(history[us][m.from()][m.to()], bonus);
        int p_idx = piece_index(us, moved_pt);
        if (ply >= 1 && prev_piece_stack[ply - 1] >= 0) {
            update_hist_entry(cont_history[prev_piece_stack[ply - 1]][prev_to_stack[ply - 1]][p_idx][m.to()], bonus);
        }
        if (ply >= 2 && prev_piece_stack[ply - 2] >= 0) {
            update_hist_entry(cont_history[prev_piece_stack[ply - 2]][prev_to_stack[ply - 2]][p_idx][m.to()], bonus / 2);
        }
        if (ply >= 4 && prev_piece_stack[ply - 4] >= 0) {
            update_hist_entry(cont_history[prev_piece_stack[ply - 4]][prev_to_stack[ply - 4]][p_idx][m.to()], bonus / 4);
        }
    }

    inline int get_quiet_history_score(Color us, const Move& m, PieceType moved_pt, int ply) {
        int s = history[us][m.from()][m.to()];
        if (moved_pt != NO_PIECE_TYPE) {
            int p_idx = piece_index(us, moved_pt);
            if (ply >= 1 && prev_piece_stack[ply - 1] >= 0) {
                s += cont_history[prev_piece_stack[ply - 1]][prev_to_stack[ply - 1]][p_idx][m.to()];
            }
            if (ply >= 2 && prev_piece_stack[ply - 2] >= 0) {
                s += cont_history[prev_piece_stack[ply - 2]][prev_to_stack[ply - 2]][p_idx][m.to()] / 2;
            }
            if (ply >= 4 && prev_piece_stack[ply - 4] >= 0) {
                s += cont_history[prev_piece_stack[ply - 4]][prev_to_stack[ply - 4]][p_idx][m.to()] / 4;
            }
        }
        return s;
    }

    inline PieceType victim_type_of(const Board& board, const Move& m) {
        if (m.flags() == EP_CAPTURE) return PAWN;
        if (!m.is_capture()) return NO_PIECE_TYPE;
        Color enemy = (board.side_to_move == WHITE) ? BLACK : WHITE;
        return board.piece_at(enemy, m.to());
    }

    inline int mvv_lva(const Move& m, PieceType attacker, PieceType victim) {
        int victim_score = 0;
        if (m.is_promotion()) {
            static const int promo_bonus[4] = { 244, 284, 357, 1017 };
            victim_score += promo_bonus[m.flags() & 3];
        }
        if (victim != NO_PIECE_TYPE) victim_score += Eval::piece_values[victim];
        int attacker_score = (attacker != NO_PIECE_TYPE) ? Eval::piece_values[attacker] : 0;
        return victim_score * 10 - attacker_score;
    }

    inline void pick_next_move(MoveGen::MoveList& moves, int scores[], int start) {
        int best_idx = start;
        int best_score = scores[start];
        for (int i = start + 1; i < moves.count; ++i) {
            if (scores[i] > best_score) {
                best_score = scores[i];
                best_idx = i;
            }
        }
        if (best_idx != start) {
            std::swap(moves[start], moves[best_idx]);
            std::swap(scores[start], scores[best_idx]);
        }
    }

    inline void score_moves(const Board& board, const MoveGen::MoveList& moves, int scores[],
                            const Move& tt_move, int ply, bool is_qsearch) {
        Color us = board.side_to_move;
        Move prev_move = (ply >= 1) ? prev_move_stack[ply - 1] : Move();
        Move cm = (!prev_move.is_null()) ? countermoves[us][prev_move.from()][prev_move.to()] : Move();

        for (int i = 0; i < moves.count; ++i) {
            const Move& m = moves[i];
            if (!tt_move.is_null() && m == tt_move) {
                scores[i] = 2000000;
                continue;
            }
            PieceType attacker = board.piece_at(us, m.from());
            if (m.is_capture() || m.is_promotion()) {
                PieceType victim = victim_type_of(board, m);
                int base = mvv_lva(m, attacker, victim);
                if (attacker != NO_PIECE_TYPE && victim != NO_PIECE_TYPE) {
                    base += cap_history[piece_index(us, attacker)][m.to()][victim] / 4;
                }
                if (!is_qsearch && m.is_capture() && !MoveGen::see_capture(board, m, 0)) {
                    scores[i] = -500000 + base;
                } else {
                    scores[i] = 1000000 + base;
                }
            } else if (!is_qsearch && m == killer_moves[ply][0]) {
                scores[i] = 500000;
            } else if (!is_qsearch && m == killer_moves[ply][1]) {
                scores[i] = 400000;
            } else if (!is_qsearch && !cm.is_null() && m == cm) {
                scores[i] = 300000;
            } else {
                scores[i] = get_quiet_history_score(us, m, attacker, ply);
            }
        }
    }

    int quiescence_search(Board& board, int alpha, int beta, int ply) {
        count_node_and_check_limits();
        if (should_stop()) return 0;
        if (ply >= MAX_PLY - 1) return Eval::evaluate(board);
        if (board.is_insufficient_material()) return 0;

        int alpha_orig = alpha;
        uint64_t hash = board.hash;
        int tt_depth = -1, tt_score = 0, tt_eval = TT_NO_EVAL;
        HashFlag tt_flag = HASH_NONE;
        Move tt_move;

        if (TT::probe(hash, tt_depth, tt_score, tt_eval, tt_flag, tt_move, ply)) {
            if (tt_flag == HASH_EXACT ||
                (tt_flag == HASH_ALPHA && tt_score <= alpha) ||
                (tt_flag == HASH_BETA && tt_score >= beta)) {
                return tt_score;
            }
        }

        Square king_sq = board.get_king_square(board.side_to_move);
        Color enemy = (board.side_to_move == WHITE) ? BLACK : WHITE;
        bool in_check = (king_sq != NO_SQUARE) && MoveGen::is_square_attacked(board, king_sq, enemy);

        int raw_eval = TT_NO_EVAL;
        int stand_pat = -INF;
        int best_score = -INF;
        if (!in_check) {
            raw_eval = (tt_eval != TT_NO_EVAL) ? tt_eval : Eval::evaluate(board);
            stand_pat = adjust_eval_with_corr(board, raw_eval);
            best_score = stand_pat;
            if (stand_pat >= beta) {
                TT::record(hash, 0, stand_pat, raw_eval, HASH_BETA, Move(), ply);
                return stand_pat;
            }
            if (stand_pat > alpha) {
                alpha = stand_pat;
            }
        }

        MoveGen::MoveList moves;
        MoveGen::generate_moves(board, moves, !in_check);

        int scores[256];
        score_moves(board, moves, scores, tt_move, ply, true);

        int legal_moves = 0;
        Move best_move;

        for (int i = 0; i < moves.count; ++i) {
            pick_next_move(moves, scores, i);
            const Move& m = moves[i];

            if (!in_check) {
                if (m.is_capture() && !MoveGen::see_capture(board, m, 0)) {
                    continue;
                }
                if (!m.is_promotion()) {
                    PieceType victim = victim_type_of(board, m);
                    int gain = (victim != NO_PIECE_TYPE) ? Eval::piece_values[victim] : 0;
                    if (stand_pat + gain + 200 < alpha) {
                        continue;
                    }
                }
            }

            UndoState undo;
            if (!board.make_move(m, undo)) continue;
            TT::prefetch(board.hash);
            ++legal_moves;

            int score = -quiescence_search(board, -beta, -alpha, ply + 1);
            board.unmake_move(m, undo);
            if (should_stop()) return 0;

            if (score > best_score) {
                best_score = score;
                best_move = m;
            }
            if (score > alpha) {
                alpha = score;
            }
            if (alpha >= beta) {
                TT::record(hash, 0, best_score, raw_eval, HASH_BETA, m, ply);
                return best_score;
            }
        }

        if (in_check && legal_moves == 0) {
            return -INF + ply;
        }

        HashFlag flag = (best_score > alpha_orig) ? HASH_EXACT : HASH_ALPHA;
        TT::record(hash, 0, best_score, raw_eval, flag, best_move, ply);
        return best_score;
    }

    int alpha_beta(Board& board, int depth, int alpha, int beta, int ply,
                   bool allow_null, int extensions_used, Move excluded_move = Move(), bool cut_node = false) {
        if (ply < MAX_PLY) pv_length[ply] = ply;
        count_node_and_check_limits();
        if (should_stop()) return 0;

        if (ply >= MAX_PLY - 1) return Eval::evaluate(board);

        int hist_idx = base_hist_len - 1 + ply;
        if (hist_idx >= 0 && hist_idx < MAX_POS_HISTORY) {
            pos_history[hist_idx] = board.hash;
        }

        if (ply > 0) {
            if (board.is_insufficient_material() || is_repetition(board, ply)) {
                return 0;
            }
            alpha = std::max(alpha, -INF + ply);
            beta = std::min(beta, INF - ply - 1);
            if (alpha >= beta) return alpha;
        }

        const bool is_pv = (beta - alpha > 1);
        int alpha_orig = alpha;
        uint64_t hash = board.hash;
        int tt_depth = -1, tt_score = 0, tt_eval = TT_NO_EVAL;
        HashFlag tt_flag = HASH_NONE;
        Move tt_move;
        bool tt_pv = false;

        bool tt_hit = excluded_move.is_null() &&
                      TT::probe(hash, tt_depth, tt_score, tt_eval, tt_flag, tt_move, ply, &tt_pv);
        const bool pv_node = is_pv || (tt_hit && tt_pv);

        if (tt_hit && !is_pv && tt_depth >= depth) {
            if (tt_flag == HASH_EXACT ||
                (tt_flag == HASH_ALPHA && tt_score <= alpha) ||
                (tt_flag == HASH_BETA && tt_score >= beta)) {
                return tt_score;
            }
        }

        Square king_sq = board.get_king_square(board.side_to_move);
        Color enemy = (board.side_to_move == WHITE) ? BLACK : WHITE;
        bool in_check = (king_sq != NO_SQUARE) && MoveGen::is_square_attacked(board, king_sq, enemy);
        in_check_stack[ply] = in_check;

        if (ply > 0 && board.half_move_clock >= 100 && !in_check) {
            return 0;
        }

        if (depth <= 0) {
            return quiescence_search(board, alpha, beta, ply);
        }

        // --- STATIC EVAL (reusing TT cached eval when available) ---
        int raw_eval = TT_NO_EVAL;
        int static_eval = -INF;
        bool improving = false;
        if (!in_check) {
            raw_eval = (tt_hit && tt_eval != TT_NO_EVAL) ? tt_eval : Eval::evaluate(board);
            static_eval = adjust_eval_with_corr(board, raw_eval);
            static_eval_stack[ply] = static_eval;
            if (ply >= 2 && !in_check_stack[ply - 2]) {
                improving = (static_eval > static_eval_stack[ply - 2]);
            } else if (ply >= 4 && !in_check_stack[ply - 4]) {
                improving = (static_eval > static_eval_stack[ply - 4]);
            }
        } else {
            static_eval_stack[ply] = -INF;
        }

        // --- INTERNAL ITERATIVE REDUCTIONS (IIR) ---
        if (!in_check && excluded_move.is_null() && tt_move.is_null() &&
            ((is_pv && depth >= 5) || (!is_pv && depth >= 4))) {
            --depth;
        }

        // --- REVERSE FUTILITY PRUNING (RFP) ---
        if (!is_pv && !in_check && excluded_move.is_null() && depth <= 7 &&
            std::abs(beta) < MATE_SCORE_BOUND) {
            int margin = 80 * depth - 45 * (improving ? 1 : 0);
            if (static_eval - margin >= beta) {
                return static_eval;
            }
        }

        // --- RAZORING ---
        if (!is_pv && !in_check && excluded_move.is_null() && depth <= 2 &&
            std::abs(alpha) < MATE_SCORE_BOUND) {
            int razor_margin = 180 + 180 * depth;
            if (static_eval + razor_margin <= alpha) {
                int qscore = quiescence_search(board, alpha, alpha + 1, ply);
                if (should_stop()) return 0;
                if (qscore <= alpha) return qscore;
            }
        }

        // --- NULL MOVE PRUNING (NMP) + VERIFICATION ---
        if (!is_pv && allow_null && !in_check && excluded_move.is_null() && depth >= 3 &&
            std::abs(beta) < MATE_SCORE_BOUND && static_eval >= beta) {
            Bitboard non_pawn_pieces = board.colors[board.side_to_move]
                                     ^ board.pieces[board.side_to_move][PAWN]
                                     ^ board.pieces[board.side_to_move][KING];
            if (non_pawn_pieces) {
                UndoState null_undo;
                board.make_null_move(null_undo);
                TT::prefetch(board.hash);
                prev_piece_stack[ply] = -1;
                prev_to_stack[ply] = -1;
                prev_move_stack[ply] = Move();

                int R = 3 + depth / 6 + std::min(3, (static_eval - beta) / 240);
                int null_score = -alpha_beta(board, depth - 1 - R, -beta, -beta + 1, ply + 1, false, extensions_used, Move(), !cut_node);
                board.unmake_null_move(null_undo);
                if (should_stop()) return 0;

                if (null_score >= beta) {
                    if (null_score >= MATE_SCORE_BOUND) null_score = beta;
                    if (depth < 12) return null_score;

                    int ver = alpha_beta(board, depth - 1 - R, beta - 1, beta, ply, false, extensions_used, Move(), true);
                    if (should_stop()) return 0;
                    if (ver >= beta) return null_score;
                }
            }
        }

        // --- PROBCUT ---
        if (!is_pv && !in_check && excluded_move.is_null() && depth >= 5 &&
            std::abs(beta) < MATE_SCORE_BOUND) {
            int pc_beta = beta + 180;
            int threshold = pc_beta - static_eval;
            if (threshold > 0) {
                MoveGen::MoveList pc_moves;
                MoveGen::generate_moves(board, pc_moves, true);
                int pc_scores[256];
                score_moves(board, pc_moves, pc_scores, tt_move, ply, true);

                for (int i = 0; i < pc_moves.count; ++i) {
                    pick_next_move(pc_moves, pc_scores, i);
                    const Move& m = pc_moves[i];
                    if (m.is_capture() && !MoveGen::see_capture(board, m, threshold)) continue;

                    PieceType mp = board.piece_at(board.side_to_move, m.from());
                    UndoState pc_undo;
                    if (!board.make_move(m, pc_undo)) continue;
                    TT::prefetch(board.hash);

                    prev_piece_stack[ply] = (mp != NO_PIECE_TYPE) ? piece_index(static_cast<Color>(board.side_to_move ^ 1), mp) : -1;
                    prev_to_stack[ply] = m.to();
                    prev_move_stack[ply] = m;

                    int qscore = -quiescence_search(board, -pc_beta, -pc_beta + 1, ply + 1);
                    if (should_stop()) {
                        board.unmake_move(m, pc_undo);
                        return 0;
                    }
                    if (qscore >= pc_beta) {
                        int score = -alpha_beta(board, depth - 4, -pc_beta, -pc_beta + 1, ply + 1, true, extensions_used, Move(), !cut_node);
                        board.unmake_move(m, pc_undo);
                        if (should_stop()) return 0;
                        if (score >= pc_beta) {
                            TT::record(hash, depth - 3, score, raw_eval, HASH_BETA, m, ply, pv_node);
                            return score;
                        }
                    } else {
                        board.unmake_move(m, pc_undo);
                    }
                }
            }
        }

        // --- SINGULAR EXTENSIONS SETUP ---
        bool can_try_singular = (depth >= 7 && !tt_move.is_null() && excluded_move.is_null() &&
                                 tt_hit && tt_depth >= depth - 3 &&
                                 (tt_flag == HASH_BETA || tt_flag == HASH_EXACT) &&
                                 std::abs(tt_score) < MATE_SCORE_BOUND &&
                                 extensions_used < MAX_EXTENSIONS && ply < MAX_PLY - 8);

        bool futility_pruning = false;
        static const int futility_margin[5] = { 0, 120, 260, 420, 600 };
        if (!is_pv && depth <= 4 && !in_check && excluded_move.is_null() && std::abs(alpha) < MATE_SCORE_BOUND) {
            if (static_eval + futility_margin[depth] <= alpha) {
                futility_pruning = true;
            }
        }

        const Color us = board.side_to_move;
        const Square enemy_king_sq = board.get_king_square(enemy);
        int legal_moves = 0;
        int quiet_searched = 0;
        int best_score = -INF;
        Move best_move_for_this_node;
        Move quiet_tried[64];
        PieceType quiet_piece_tried[64];
        int quiet_tried_count = 0;
        Move cap_tried[32];
        PieceType cap_victim_tried[32];
        PieceType cap_attacker_tried[32];
        int cap_tried_count = 0;
        bool cutoff = false;

        // Shared lambda to search a single move (supports staged TT move before movegen!).
        auto search_move = [&](const Move& m, bool is_bad_cap = false, int cached_hscore = 0, bool has_hscore = false) -> bool {
            bool is_quiet = !m.is_capture() && !m.is_promotion();
            bool is_killer = (m == killer_moves[ply][0] || m == killer_moves[ply][1]);
            PieceType moved_pt = board.piece_at(us, m.from());
            PieceType victim_pt = victim_type_of(board, m);

            // Pre-move SEE pruning check (avoids unmake+remake overhead!)
            bool see_prune_fail = false;
            if (!is_pv && !in_check && m != tt_move && best_score > -INF) {
                if (is_quiet && depth <= 5 && !is_killer && moved_pt != NO_PIECE_TYPE &&
                    m.flags() != KING_CASTLE && m.flags() != QUEEN_CASTLE &&
                    Eval::piece_values[moved_pt] > 35 * depth * depth) {
                    int to_rank = Types::rank_of(m.to());
                    bool maybe_passed = (moved_pt == PAWN) && ((us == WHITE) ? (to_rank >= 4) : (to_rank <= 3));
                    if (!maybe_passed && !MoveGen::see_capture(board, m, -35 * depth * depth)) {
                        see_prune_fail = true;
                    }
                } else if (is_bad_cap && m.is_capture() && !m.is_promotion() && depth <= 4) {
                    if (!MoveGen::see_capture(board, m, -90 * depth)) {
                        see_prune_fail = true;
                    }
                }
            }

            UndoState undo;
            if (!board.make_move(m, undo)) return false;
            TT::prefetch(board.hash);

            legal_moves++;

            bool gives_check = (enemy_king_sq != NO_SQUARE) &&
                               MoveGen::is_square_attacked(board, enemy_king_sq, us);

            if (ply > 0 && board.half_move_clock >= 100 && in_check) {
                board.unmake_move(m, undo);
                best_score = 0;
                cutoff = true;
                return true;
            }

            if (see_prune_fail && !gives_check) {
                board.unmake_move(m, undo);
                return false;
            }

            bool is_passed_push = is_quiet && is_advanced_passed_pawn_push(board, m, us, moved_pt);

            // LMP
            int lmp_limit = (3 + depth * depth) / (improving ? 1 : 2);
            if (!is_pv && depth <= 5 && !in_check && !gives_check && is_quiet &&
                !is_killer && !is_passed_push &&
                quiet_searched >= lmp_limit) {
                board.unmake_move(m, undo);
                return false;
            }

            // Futility pruning
            if (futility_pruning && is_quiet && !gives_check && !is_killer &&
                m != tt_move && !is_passed_push &&
                best_score > -INF) {
                board.unmake_move(m, undo);
                return false;
            }

            // Quiet History Pruning (reuses cached hscore when available to avoid 3x cont_history misses!)
            int hscore = is_quiet ? (has_hscore ? cached_hscore : get_quiet_history_score(us, m, moved_pt, ply)) : 0;
            if (!is_pv && depth <= 4 && !in_check && !gives_check && is_quiet &&
                !is_killer && m != tt_move && !is_passed_push &&
                best_score > -INF && hscore < -2048 * depth) {
                board.unmake_move(m, undo);
                return false;
            }

            int extension = 0;
            if (can_try_singular && m == tt_move) {
                // Temporarily unmake to run singular exclusion search on parent position
                board.unmake_move(m, undo);
                int se_beta = tt_score - 2 * depth;
                int saved_se = static_eval_stack[ply];
                int se_score = alpha_beta(board, (depth - 1) / 2, se_beta - 1, se_beta,
                                          ply, false, extensions_used, m, cut_node);
                static_eval_stack[ply] = saved_se;
                if (should_stop()) return true;

                if (se_score < se_beta) {
                    extension = (!is_pv && se_score < se_beta - 50 && extensions_used + 2 <= MAX_EXTENSIONS) ? 2 : 1;
                } else if (se_beta >= beta) {
                    best_score = se_beta; // Multi-Cut pruning
                    cutoff = true;
                    return true;
                } else if (!is_pv && depth >= 8 && tt_score >= beta) {
                    extension = -1; // Negative extension when TT move isn't singular
                }
                board.make_move(m, undo);
                TT::prefetch(board.hash);
            } else if (gives_check && extensions_used < MAX_EXTENSIONS && ply < MAX_PLY - 4) {
                extension = 1;
            }

            if (is_quiet) {
                ++quiet_searched;
                if (quiet_tried_count < 64) {
                    quiet_tried[quiet_tried_count] = m;
                    quiet_piece_tried[quiet_tried_count] = moved_pt;
                    ++quiet_tried_count;
                }
            } else if (m.is_capture() && moved_pt != NO_PIECE_TYPE && victim_pt != NO_PIECE_TYPE && cap_tried_count < 32) {
                cap_tried[cap_tried_count] = m;
                cap_attacker_tried[cap_tried_count] = moved_pt;
                cap_victim_tried[cap_tried_count] = victim_pt;
                ++cap_tried_count;
            }

            prev_piece_stack[ply] = (moved_pt != NO_PIECE_TYPE) ? piece_index(us, moved_pt) : -1;
            prev_to_stack[ply] = m.to();
            prev_move_stack[ply] = m;

            int new_depth = depth - 1 + extension;
            int next_ext = extensions_used + std::max(0, extension);
            int score;

            if (legal_moves == 1) {
                score = -alpha_beta(board, new_depth, -beta, -alpha, ply + 1, true, next_ext, Move(), false);
            } else {
                int reduction = 0;
                if (depth >= 3 && legal_moves > (is_pv ? 3 : 2) && is_quiet &&
                    !in_check && !gives_check && extension <= 0) {
                    int r_d = std::min(depth, MAX_PLY - 1);
                    int r_m = std::min(legal_moves, 63);
                    reduction = lmr_table[r_d][r_m];
                    if (!pv_node) ++reduction;
                    if (!improving) ++reduction;
                    if (cut_node) ++reduction;
                    if (is_killer) --reduction;
                    reduction -= hscore / 8192;
                    reduction = std::clamp(reduction, 0, std::max(0, new_depth - 1));
                }

                score = -alpha_beta(board, new_depth - reduction, -alpha - 1, -alpha, ply + 1, true, next_ext, Move(), true);
                if (!should_stop() && reduction > 0 && score > alpha) {
                    int re_depth = new_depth;
                    if (best_score > -INF) {
                        if (score > best_score + 60) ++re_depth;
                        else if (score < best_score + new_depth) --re_depth;
                        re_depth = std::clamp(re_depth, 0, MAX_PLY - 4);
                    }
                    score = -alpha_beta(board, re_depth, -alpha - 1, -alpha, ply + 1, true, next_ext, Move(), !cut_node);
                }
                if (!should_stop() && score > alpha && score < beta) {
                    score = -alpha_beta(board, new_depth, -beta, -alpha, ply + 1, true, next_ext, Move(), false);
                }
            }

            board.unmake_move(m, undo);
            if (should_stop()) return true;

            if (score > best_score) {
                best_score = score;
                best_move_for_this_node = m;
            }
            if (score > alpha) {
                alpha = score;
                pv_table[ply][ply] = m;
                for (int next_ply = ply + 1; next_ply < pv_length[ply + 1]; ++next_ply) {
                    pv_table[ply][next_ply] = pv_table[ply + 1][next_ply];
                }
                pv_length[ply] = pv_length[ply + 1];
            }
            if (alpha >= beta) {
                int bonus = std::min(depth * depth + depth - 1, 2000);
                if (is_quiet) {
                    if (killer_moves[ply][0] != m) {
                        killer_moves[ply][1] = killer_moves[ply][0];
                        killer_moves[ply][0] = m;
                    }
                    if (ply >= 1 && !prev_move_stack[ply - 1].is_null()) {
                        Move pm = prev_move_stack[ply - 1];
                        countermoves[us][pm.from()][pm.to()] = m;
                    }
                    if (moved_pt != NO_PIECE_TYPE) {
                        update_quiet_histories(us, m, moved_pt, ply, bonus);
                        for (int q = 0; q < quiet_tried_count - 1; ++q) {
                            PieceType qpt = quiet_piece_tried[q];
                            if (qpt != NO_PIECE_TYPE) {
                                update_quiet_histories(us, quiet_tried[q], qpt, ply, -bonus / 2);
                            }
                        }
                    }
                } else if (m.is_capture() && moved_pt != NO_PIECE_TYPE && victim_pt != NO_PIECE_TYPE) {
                    update_hist_entry(cap_history[piece_index(us, moved_pt)][m.to()][victim_pt], bonus);
                }
                for (int c = 0; c < cap_tried_count; ++c) {
                    if (cap_tried[c] != m) {
                        update_hist_entry(cap_history[piece_index(us, cap_attacker_tried[c])][cap_tried[c].to()][cap_victim_tried[c]], -bonus / 2);
                    }
                }
                cutoff = true;
                return true;
            }
            return false;
        };

        // --- FULL STAGED MOVE GENERATION ---
        // Stage 0: TT move BEFORE generating any moves
        bool tried_tt = false;
        if (!tt_move.is_null() && excluded_move.is_null() && board.is_pseudo_legal(tt_move)) {
            tried_tt = true;
            search_move(tt_move);
            if (should_stop()) return 0;
            if (cutoff) {
                if (best_score == 0 && ply > 0 && board.half_move_clock >= 100 && in_check) return 0;
                if (can_try_singular && best_move_for_this_node.is_null()) return best_score;
            }
        }

        // Stage 1: Good captures & promotions (defer bad captures to Stage 3)
        Move bad_caps[64];
        int bad_cap_count = 0;
        if (!cutoff) {
            MoveGen::MoveList cap_moves;
            MoveGen::generate_moves(board, cap_moves, MoveGen::GEN_CAPTURES);
            int cap_scores[256];
            score_moves(board, cap_moves, cap_scores, tt_move, ply, true);

            for (int i = 0; i < cap_moves.count; ++i) {
                pick_next_move(cap_moves, cap_scores, i);
                const Move& m = cap_moves[i];
                if (tried_tt && m == tt_move) continue;
                if (!excluded_move.is_null() && m == excluded_move) continue;
                if (m.is_capture() && !m.is_promotion() && !MoveGen::see_capture(board, m, 0)) {
                    if (bad_cap_count < 64) bad_caps[bad_cap_count++] = m;
                    continue;
                }
                search_move(m);
                if (should_stop()) return 0;
                if (cutoff) break;
            }
        }

        // Stage 2: Quiet moves (only generated if no TT or good-capture cutoff!)
        if (!cutoff) {
            MoveGen::MoveList quiet_moves;
            MoveGen::generate_moves(board, quiet_moves, MoveGen::GEN_QUIETS);
            int quiet_scores[256];
            score_moves(board, quiet_moves, quiet_scores, tt_move, ply, false);

            for (int i = 0; i < quiet_moves.count; ++i) {
                pick_next_move(quiet_moves, quiet_scores, i);
                const Move& m = quiet_moves[i];
                if (tried_tt && m == tt_move) continue;
                if (!excluded_move.is_null() && m == excluded_move) continue;
                bool normal_quiet = (quiet_scores[i] < 200000);
                search_move(m, false, quiet_scores[i], normal_quiet);
                if (should_stop()) return 0;
                if (cutoff) break;
            }
        }

        // Stage 3: Bad captures (already sorted by MVV-LVA + capture history)
        if (!cutoff) {
            for (int i = 0; i < bad_cap_count; ++i) {
                search_move(bad_caps[i], true);
                if (should_stop()) return 0;
                if (cutoff) break;
            }
        }

        if (ply > 0 && board.half_move_clock >= 100 && in_check && cutoff && best_score == 0 && best_move_for_this_node.is_null()) {
            return 0;
        }
        if (legal_moves == 0) {
            if (!excluded_move.is_null()) return alpha;
            if (in_check) return -INF + ply;
            return 0;
        }

        if (!should_stop() && excluded_move.is_null() && !(can_try_singular && cutoff && best_move_for_this_node.is_null())) {
            HashFlag flag = HASH_ALPHA;
            if (best_score >= beta) flag = HASH_BETA;
            else if (best_score > alpha_orig) flag = HASH_EXACT;
            TT::record(hash, depth, best_score, raw_eval, flag, best_move_for_this_node, ply, pv_node);

            if (!in_check && std::abs(best_score) < MATE_SCORE_BOUND &&
                (best_move_for_this_node.is_null() || (!best_move_for_this_node.is_capture() && !best_move_for_this_node.is_promotion())) &&
                !((flag == HASH_ALPHA && best_score >= static_eval) || (flag == HASH_BETA && best_score <= static_eval))) {
                update_corr_history(board, depth, best_score - static_eval);
            }
        }

        return best_score;
    }

    void search_worker(Board board, int target_depth, int thread_id,
                       long long search_start_ms, long long soft_time_ms, Move* out_best_move) {
        my_thread_id = thread_id;
        local_nodes = 0;
        reported_nodes = 0;

        int hist_count = static_cast<int>(std::min<size_t>(root_game_history.size(), MAX_POS_HISTORY - MAX_PLY - 4));
        if (hist_count > 0) {
            size_t offset = root_game_history.size() - hist_count;
            for (int i = 0; i < hist_count; ++i) {
                pos_history[i] = root_game_history[offset + i];
            }
            base_hist_len = hist_count;
        } else {
            pos_history[0] = board.hash;
            base_hist_len = 1;
        }

        for (int i = 0; i < MAX_PLY; ++i) {
            killer_moves[i][0] = Move();
            killer_moves[i][1] = Move();
            pv_length[i] = 0;
            static_eval_stack[i] = -INF;
            in_check_stack[i] = false;
            prev_piece_stack[i] = -1;
            prev_to_stack[i] = -1;
            prev_move_stack[i] = Move();
        }
        for (int c = 0; c < 2; ++c)
            for (int f = 0; f < 64; ++f)
                for (int t = 0; t < 64; ++t)
                    history[c][f][t] = static_cast<int16_t>(history[c][f][t] / 2);
        for (int p = 0; p < 12; ++p)
            for (int sq = 0; sq < 64; ++sq)
                for (int v = 0; v < 6; ++v)
                    cap_history[p][sq][v] = static_cast<int16_t>(cap_history[p][sq][v] / 2);
        for (int p1 = 0; p1 < 12; ++p1)
            for (int s1 = 0; s1 < 64; ++s1)
                for (int p2 = 0; p2 < 12; ++p2)
                    for (int s2 = 0; s2 < 64; ++s2)
                        cont_history[p1][s1][p2][s2] = static_cast<int16_t>(cont_history[p1][s1][p2][s2] / 2);
        for (int c = 0; c < 2; ++c) {
            for (int i = 0; i < MAX_CORR_HIST; ++i) {
                corr_history_pawn[c][i] = (corr_history_pawn[c][i] * 3) / 4;
                corr_history_minor[c][i] = (corr_history_minor[c][i] * 3) / 4;
            }
        }

        Move best_move_overall;
        int max_depth = (target_depth > 0) ? std::min(target_depth, MAX_PLY - 2) : (MAX_PLY - 2);
        int last_score = 0;
        int stability = 0;

        MoveGen::MoveList root_moves;
        MoveGen::generate_moves(board, root_moves, false);

        MoveGen::MoveList legal_root_moves;
        for (const Move& m : root_moves) {
            UndoState undo;
            if (board.make_move(m, undo)) {
                legal_root_moves.push_back(m);
                board.unmake_move(m, undo);
            }
        }

        if (legal_root_moves.empty()) {
            flush_nodes();
            if (out_best_move) *out_best_move = Move();
            return;
        }

        best_move_overall = legal_root_moves[0];

        for (int current_depth = 1; current_depth <= max_depth; ++current_depth) {
            if (should_stop()) break;

            if (thread_id > 0 && current_depth < max_depth) {
                if (thread_id >= 2 && current_depth == 1) continue;
                if (current_depth >= 2 && ((current_depth + thread_id) & 1) == 0) continue;
            }

            int scores[256];
            for (int i = 0; i < legal_root_moves.count; ++i) {
                const Move& m = legal_root_moves[i];
                PieceType attacker = board.piece_at(board.side_to_move, m.from());
                PieceType victim = victim_type_of(board, m);
                scores[i] = mvv_lva(m, attacker, victim);
                if (!best_move_overall.is_null() && m == best_move_overall) {
                    scores[i] += 1000000;
                }
            }
            for (int i = 0; i < legal_root_moves.count; ++i) {
                pick_next_move(legal_root_moves, scores, i);
            }

            int delta = 20;
            int alpha = -INF;
            int beta = INF;
            if (current_depth >= 4 && std::abs(last_score) < MATE_SCORE_BOUND) {
                alpha = std::max(-INF, last_score - delta);
                beta = std::min(INF, last_score + delta);
            }

            int best_score = -INF;
            Move best_move_for_depth;
            bool has_move = false;
            bool failed_high = false;
            long long iter_move_nodes[256] = {};
            long long iter_total_nodes = 0;

            while (true) {
                best_score = -INF;
                has_move = false;
                failed_high = false;
                pv_length[0] = 0;
                int loop_alpha = alpha;

                for (int i = 0; i < legal_root_moves.count; ++i) {
                    const Move& m = legal_root_moves[i];
                    PieceType moved_pt = board.piece_at(board.side_to_move, m.from());
                    Color root_us = board.side_to_move;
                    UndoState undo;
                    board.make_move(m, undo);
                    TT::prefetch(board.hash);

                    prev_piece_stack[0] = (moved_pt != NO_PIECE_TYPE) ? piece_index(root_us, moved_pt) : -1;
                    prev_to_stack[0] = m.to();
                    prev_move_stack[0] = m;

                    long long nodes_before = local_nodes;
                    int score;
                    if (i == 0) {
                        score = -alpha_beta(board, current_depth - 1, -beta, -loop_alpha, 1, true, 0, Move(), false);
                    } else {
                        score = -alpha_beta(board, current_depth - 1, -loop_alpha - 1, -loop_alpha, 1, true, 0, Move(), true);
                        if (!should_stop() && score > loop_alpha && score < beta) {
                            score = -alpha_beta(board, current_depth - 1, -beta, -loop_alpha, 1, true, 0, Move(), false);
                        }
                    }
                    long long delta_nodes = local_nodes - nodes_before;
                    iter_move_nodes[i] += delta_nodes;
                    iter_total_nodes += delta_nodes;

                    board.unmake_move(m, undo);
                    if (should_stop()) break;

                    if (score > best_score || !has_move) {
                        best_score = score;
                        best_move_for_depth = m;
                        has_move = true;
                    }
                    if (score > loop_alpha) {
                        loop_alpha = score;
                        pv_table[0][0] = m;
                        for (int next_ply = 1; next_ply < pv_length[1]; ++next_ply) {
                            pv_table[0][next_ply] = pv_table[1][next_ply];
                        }
                        pv_length[0] = pv_length[1];
                    }
                    if (score >= beta) {
                        failed_high = true;
                        break;
                    }
                }

                if (should_stop()) break;

                if (best_score <= alpha && alpha != -INF) {
                    delta *= 2;
                    alpha = (delta > 560) ? -INF : std::max(-INF, last_score - delta);
                    continue;
                }
                if (failed_high && beta != INF) {
                    delta *= 2;
                    beta = (delta > 560) ? INF : std::min(INF, last_score + delta);
                    continue;
                }
                break;
            }

            if (should_stop()) break;

            if (has_move) {
                if (best_move_for_depth == best_move_overall) {
                    stability = std::min(stability + 1, 6);
                } else {
                    stability = 0;
                }
                int score_drop = last_score - best_score;
                best_move_overall = best_move_for_depth;
                last_score = best_score;

                if (thread_id == 0) {
                    flush_nodes();
                    long long elapsed_ms = std::max(1LL, current_time_ms() - search_start_ms);
                    long long total_nodes = global_nodes.load(std::memory_order_relaxed);
                    long long nps = (total_nodes * 1000LL) / elapsed_ms;

                    if (!search_silent) {
                        std::ostringstream oss;
                        oss << "info depth " << current_depth;
                        if (std::abs(last_score) >= MATE_SCORE_BOUND) {
                            int plies = INF - std::abs(last_score);
                            int mate_moves = (plies + 1) / 2;
                            oss << " score mate " << (last_score > 0 ? mate_moves : -mate_moves);
                        } else {
                            oss << " score cp " << last_score;
                        }
                        oss << " nodes " << total_nodes
                            << " nps " << nps
                            << " time " << elapsed_ms
                            << " pv";
                        if (pv_length[0] > 0) {
                            for (int p = 0; p < pv_length[0]; ++p) {
                                oss << " " << pv_table[0][p].to_string();
                            }
                        } else {
                            oss << " " << best_move_overall.to_string();
                        }
                        oss << '\n';
                        std::cout << oss.str() << std::flush;
                    }

                    if (soft_time_ms > 0 && current_depth >= 6) {
                        double factor = 1.0 - 0.06 * stability;
                        if (iter_total_nodes > 0) {
                            long long best_nodes = 0;
                            for (int i = 0; i < legal_root_moves.count; ++i) {
                                if (legal_root_moves[i] == best_move_overall) {
                                    best_nodes = iter_move_nodes[i];
                                    break;
                                }
                            }
                            double best_frac = static_cast<double>(best_nodes) / static_cast<double>(iter_total_nodes);
                            factor *= (1.45 - best_frac);
                        }
                        if (score_drop > 35) factor += 0.35;
                        else if (score_drop > 18) factor += 0.15;
                        factor = std::clamp(factor, 0.45, 1.60);
                        if (elapsed_ms >= static_cast<long long>(soft_time_ms * factor)) {
                            stop_flag.store(true, std::memory_order_relaxed);
                            break;
                        }
                    }
                }
            }
        }

        flush_nodes();

        if (out_best_move) {
            *out_best_move = best_move_overall;
        }
    }

    Move find_best_move(Board& board, int target_depth, long long hard_time_ms,
                        long long node_limit, long long soft_time_ms, bool silent) {
        init_lmr();
        search_silent = silent;
        stop_flag.store(false, std::memory_order_relaxed);
        global_nodes.store(0, std::memory_order_relaxed);
        global_node_limit.store(node_limit, std::memory_order_relaxed);
        TT::new_search();

        const long long start_ms = current_time_ms();
        end_time_ms.store((hard_time_ms > 0) ? (start_ms + hard_time_ms) : 0, std::memory_order_relaxed);

        Move best_move;
        std::vector<std::thread> workers;
        workers.reserve(NUMBER_OF_THREADS > 1 ? NUMBER_OF_THREADS - 1 : 0);

        for (int i = 1; i < NUMBER_OF_THREADS; ++i) {
            workers.emplace_back([&board, target_depth, i, start_ms]() {
                search_worker(board, target_depth, i, start_ms, -1, nullptr);
            });
        }

        search_worker(board, target_depth, 0, start_ms, soft_time_ms, &best_move);

        stop_flag.store(true, std::memory_order_relaxed);
        for (auto& w : workers) {
            if (w.joinable()) w.join();
        }

        return best_move;
    }

    void bench(int depth) {
        static const char* BENCH_FENS[] = {
            "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
            "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
            "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
            "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1",
            "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8",
            "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10",
            "2rq1rk1/pb1nbppp/1p2pn2/3p4/2PP4/1PN2NP1/PB2PPBP/R2Q1RK1 w - - 0 10",
            "r1bqk2r/pp2bppp/2n1pn2/2pp4/3P4/2PBPN2/PP3PPP/RNBQK2R w KQkq - 2 6",
            "5rk1/pp3ppp/2n1p3/3pP3/3P4/2P1BN2/P4PPP/2R3K1 w - - 0 18",
            "r2q1rk1/1p1nbppp/p2ppn2/8/3NP3/2N1B3/PPP1BPPP/R2Q1RK1 w - - 0 10",
            "8/k7/3p4/p2P1p2/P2P1P2/8/8/K7 w - - 0 1",
            "r1bq1rk1/pppp1ppp/2n2n2/2b1p3/2B1P3/2NP1N2/PPP2PPP/R1BQ1RK1 b - - 0 6",
        };
        int saved_threads = NUMBER_OF_THREADS;
        NUMBER_OF_THREADS = 1;
        long long total_nodes = 0;
        long long t0 = current_time_ms();
        for (const char* fen : BENCH_FENS) {
            TT::clear();
            Board b;
            b.load_fen(fen);
            set_position_history({b.hash});
            find_best_move(b, depth, -1, -1, -1, true);
            total_nodes += global_nodes.load(std::memory_order_relaxed);
        }
        long long elapsed = std::max(1LL, current_time_ms() - t0);
        long long nps = (total_nodes * 1000LL) / elapsed;
        std::cout << total_nodes << " nodes " << nps << " nps (" << elapsed << " ms)" << std::endl;
        NUMBER_OF_THREADS = saved_threads;
    }
}
