#include "search.h"
#include "evaluate.h"
#include "movegen.h"
#include "tt.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <sstream>
#include <thread>
#include <vector>

namespace Search {

    const int INF = 32000;
    const int MAX_PLY = 128;
    constexpr int MATE_SCORE_BOUND = 31000;
    constexpr int MAX_HISTORY = 20000;
    constexpr int MAX_POS_HISTORY = 1024;
    constexpr int MAX_EXTENSIONS = 16;

    int NUMBER_OF_THREADS = 1;

    std::atomic<long long> end_time_ms{0};
    std::atomic<long long> global_node_limit{-1};
    std::atomic<bool> stop_flag{false};
    std::atomic<long long> global_nodes{0};

    std::vector<uint64_t> root_game_history;

    thread_local int my_thread_id = 0;
    thread_local long long local_nodes = 0;
    thread_local long long reported_nodes = 0;

    thread_local Move killer_moves[MAX_PLY][2];
    thread_local int history[2][64][64];
    thread_local Move pv_table[MAX_PLY][MAX_PLY];
    thread_local int pv_length[MAX_PLY];
    thread_local uint64_t pos_history[MAX_POS_HISTORY];
    thread_local int base_hist_len = 0;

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

    inline bool is_advanced_passed_pawn_push(const Board& board, const Move& m) {
        Color us = board.side_to_move;
        if (!Bitboards::get_bit(board.pieces[us][PAWN], m.from())) return false;
        int to_rank = Types::rank_of(m.to());
        return (us == WHITE) ? (to_rank >= 5) : (to_rank <= 2);
    }

    inline void update_history(Color side, const Move& m, int bonus) {
        int& entry = history[side][m.from()][m.to()];
        int clamped = std::clamp(bonus, -MAX_HISTORY, MAX_HISTORY);
        entry += clamped - (entry * std::abs(clamped)) / MAX_HISTORY;
    }

    inline int mvv_lva(const Board& board, const Move& m) {
        if (!m.is_capture() && !m.is_promotion()) return 0;

        int victim_score = 0;
        int attacker_score = 0;
        Square to = m.to();
        Square from = m.from();
        Color enemy = (board.side_to_move == WHITE) ? BLACK : WHITE;

        if (m.is_promotion()) {
            static const int promo_bonus[4] = { 300, 320, 450, 800 };
            victim_score += promo_bonus[m.flags() & 3];
        }

        if (m.flags() == EP_CAPTURE) {
            victim_score += Eval::piece_values[PAWN];
        } else {
            for (int p = PAWN; p <= KING; ++p) {
                if (Bitboards::get_bit(board.pieces[enemy][p], to)) {
                    victim_score += Eval::piece_values[p];
                    break;
                }
            }
        }

        for (int p = PAWN; p <= KING; ++p) {
            if (Bitboards::get_bit(board.pieces[board.side_to_move][p], from)) {
                attacker_score = Eval::piece_values[p];
                break;
            }
        }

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

    int quiescence_search(Board& board, int alpha, int beta, int ply) {
        count_node_and_check_limits();
        if (should_stop()) return 0;
        if (ply >= MAX_PLY - 1) return Eval::evaluate(board);
        if (board.is_insufficient_material()) return 0;

        int alpha_orig = alpha;
        uint64_t hash = board.hash;
        int tt_score = 0;
        Move tt_move;

        if (TT::probe(hash, 0, alpha, beta, ply, tt_score, tt_move, true)) {
            return tt_score;
        }

        Square king_sq = board.get_king_square(board.side_to_move);
        Color enemy = (board.side_to_move == WHITE) ? BLACK : WHITE;
        bool in_check = (king_sq != NO_SQUARE) && MoveGen::is_square_attacked(board, king_sq, enemy);

        int best_score = -INF;
        if (!in_check) {
            int stand_pat = Eval::evaluate(board);
            best_score = stand_pat;
            if (stand_pat >= beta) {
                TT::record(hash, 0, stand_pat, HASH_BETA, Move(), ply);
                return stand_pat;
            }
            if (stand_pat > alpha) {
                alpha = stand_pat;
            }
        }

        MoveGen::MoveList moves;
        MoveGen::generate_moves(board, moves, !in_check);

        int scores[256];
        for (int i = 0; i < moves.count; ++i) {
            const Move& m = moves[i];
            if (!tt_move.is_null() && m == tt_move) {
                scores[i] = 1000000;
            } else if (m.is_capture() || m.is_promotion()) {
                scores[i] = mvv_lva(board, m) + 500000;
            } else {
                scores[i] = history[board.side_to_move][m.from()][m.to()];
            }
        }

        int legal_moves = 0;
        Move best_move;

        for (int i = 0; i < moves.count; ++i) {
            pick_next_move(moves, scores, i);
            const Move& m = moves[i];

            if (!in_check && m.is_capture() && !MoveGen::see_capture(board, m, 0)) {
                continue;
            }

            Board next = board;
            if (next.make_move(m)) {
                ++legal_moves;
                int score = -quiescence_search(next, -beta, -alpha, ply + 1);
                if (should_stop()) return 0;

                if (score > best_score) {
                    best_score = score;
                    best_move = m;
                }
                if (score > alpha) {
                    alpha = score;
                }
                if (alpha >= beta) {
                    TT::record(hash, 0, best_score, HASH_BETA, m, ply);
                    return best_score;
                }
            }
        }

        if (in_check && legal_moves == 0) {
            return -INF + ply;
        }

        HashFlag flag = (best_score > alpha_orig) ? HASH_EXACT : HASH_ALPHA;
        TT::record(hash, 0, best_score, flag, best_move, ply);
        return best_score;
    }

    int alpha_beta(Board& board, int depth, int alpha, int beta, int ply, bool allow_null, int extensions_used) {
        if (ply < MAX_PLY) pv_length[ply] = ply;
        count_node_and_check_limits();
        if (should_stop()) return 0;

        if (ply >= MAX_PLY - 1) return Eval::evaluate(board);

        int hist_idx = base_hist_len - 1 + ply;
        if (hist_idx >= 0 && hist_idx < MAX_POS_HISTORY) {
            pos_history[hist_idx] = board.hash;
        }

        // Draw detection inside search tree
        if (ply > 0) {
            if (board.is_insufficient_material() || is_repetition(board, ply)) {
                return 0;
            }
            // Mate distance pruning
            alpha = std::max(alpha, -INF + ply);
            beta = std::min(beta, INF - ply - 1);
            if (alpha >= beta) return alpha;
        }

        const bool is_pv = (beta - alpha > 1);
        int alpha_orig = alpha;
        uint64_t hash = board.hash;
        int tt_score = 0;
        Move tt_move;

        if (TT::probe(hash, depth, alpha, beta, ply, tt_score, tt_move, !is_pv)) {
            return tt_score;
        }

        Square king_sq = board.get_king_square(board.side_to_move);
        Color enemy = (board.side_to_move == WHITE) ? BLACK : WHITE;
        bool in_check = (king_sq != NO_SQUARE) && MoveGen::is_square_attacked(board, king_sq, enemy);

        // Fifty-move rule (defer to checkmate if side to move is in check with no legal moves).
        if (ply > 0 && board.half_move_clock >= 100 && !in_check) {
            return 0;
        }

        if (depth <= 0) {
            return quiescence_search(board, alpha, beta, ply);
        }

        int static_eval = in_check ? -INF : Eval::evaluate(board);

        // --- REVERSE FUTILITY PRUNING (RFP) ---
        if (!is_pv && !in_check && depth <= 3 && std::abs(beta) < MATE_SCORE_BOUND) {
            int margin = 75 + depth * 75;
            if (static_eval - margin >= beta) {
                return static_eval;
            }
        }

        // --- NULL MOVE PRUNING (NMP) ---
        if (!is_pv && allow_null && !in_check && depth >= 3 &&
            std::abs(beta) < MATE_SCORE_BOUND && static_eval >= beta) {
            Bitboard non_pawn_pieces = board.colors[board.side_to_move]
                                     ^ board.pieces[board.side_to_move][PAWN]
                                     ^ board.pieces[board.side_to_move][KING];
            if (non_pawn_pieces) {
                Board next = board;
                next.make_null_move();
                int R = (depth > 6) ? 3 : 2;
                int null_score = -alpha_beta(next, depth - 1 - R, -beta, -beta + 1, ply + 1, false, extensions_used);
                if (should_stop()) return 0;

                if (null_score >= beta) {
                    if (null_score >= MATE_SCORE_BOUND) return beta;
                    return null_score;
                }
            }
        }

        MoveGen::MoveList moves;
        MoveGen::generate_moves(board, moves, false);

        int scores[256];
        for (int i = 0; i < moves.count; ++i) {
            const Move& m = moves[i];
            if (!tt_move.is_null() && m == tt_move) {
                scores[i] = 1000000;
            } else if (m.is_capture() || m.is_promotion()) {
                scores[i] = mvv_lva(board, m) + 500000;
            } else if (m == killer_moves[ply][0]) {
                scores[i] = 50000;
            } else if (m == killer_moves[ply][1]) {
                scores[i] = 30000;
            } else {
                scores[i] = history[board.side_to_move][m.from()][m.to()];
            }
        }

        bool futility_pruning = false;
        static const int futility_margin[4] = { 0, 150, 300, 500 };
        if (!is_pv && depth <= 3 && !in_check && std::abs(alpha) < MATE_SCORE_BOUND) {
            if (static_eval + futility_margin[depth] <= alpha) {
                futility_pruning = true;
            }
        }

        int legal_moves = 0;
        int quiet_searched = 0;
        int best_score = -INF;
        Move best_move_for_this_node;
        Move quiet_tried[64];
        int quiet_tried_count = 0;

        for (int i = 0; i < moves.count; ++i) {
            pick_next_move(moves, scores, i);
            const Move& m = moves[i];
            bool is_quiet = !m.is_capture() && !m.is_promotion();
            bool is_killer = (m == killer_moves[ply][0] || m == killer_moves[ply][1]);

            Board next = board;
            if (!next.make_move(m)) continue;

            legal_moves++;

            Square enemy_king_sq = next.get_king_square(next.side_to_move);
            bool gives_check = (enemy_king_sq != NO_SQUARE) &&
                               MoveGen::is_square_attacked(next, enemy_king_sq, board.side_to_move);

            // Fifty-move rule check once we know a legal evasion exists.
            if (ply > 0 && board.half_move_clock >= 100 && in_check) {
                return 0;
            }

            // --- LATE MOVE PRUNING (LMP) ---
            if (!is_pv && depth <= 4 && !in_check && !gives_check && is_quiet &&
                !is_killer && !is_advanced_passed_pawn_push(board, m) &&
                quiet_searched > (3 + depth * 3)) {
                continue;
            }

            // --- FUTILITY PRUNING ---
            if (futility_pruning && is_quiet && !gives_check && !is_killer &&
                m != tt_move && !is_advanced_passed_pawn_push(board, m) &&
                best_score > -INF) {
                continue;
            }

            int extension = 0;
            if (gives_check && extensions_used < MAX_EXTENSIONS && ply < MAX_PLY - 4) {
                extension = 1;
            }

            if (is_quiet) {
                ++quiet_searched;
                if (quiet_tried_count < 64) {
                    quiet_tried[quiet_tried_count++] = m;
                }
            }

            int new_depth = depth - 1 + extension;
            int next_ext = extensions_used + extension;
            int score;

            if (legal_moves == 1) {
                score = -alpha_beta(next, new_depth, -beta, -alpha, ply + 1, true, next_ext);
            } else {
                // --- LATE MOVE REDUCTION (LMR) ---
                int reduction = 0;
                if (!is_pv && depth >= 3 && legal_moves > 4 && is_quiet &&
                    !in_check && !gives_check && !is_killer && extension == 0) {
                    reduction = (depth >= 6 && legal_moves > 10) ? 2 : 1;
                }

                score = -alpha_beta(next, new_depth - reduction, -alpha - 1, -alpha, ply + 1, true, next_ext);
                if (reduction > 0 && score > alpha) {
                    score = -alpha_beta(next, new_depth, -alpha - 1, -alpha, ply + 1, true, next_ext);
                }
                if (score > alpha && score < beta) {
                    score = -alpha_beta(next, new_depth, -beta, -alpha, ply + 1, true, next_ext);
                }
            }

            if (should_stop()) return 0;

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
                if (is_quiet) {
                    if (killer_moves[ply][0] != m) {
                        killer_moves[ply][1] = killer_moves[ply][0];
                        killer_moves[ply][0] = m;
                    }
                    int bonus = depth * depth;
                    update_history(board.side_to_move, m, bonus);
                    for (int q = 0; q < quiet_tried_count - 1; ++q) {
                        update_history(board.side_to_move, quiet_tried[q], -bonus / 2);
                    }
                }
                break;
            }
        }

        if (legal_moves == 0) {
            if (in_check) {
                return -INF + ply;
            }
            return 0; // Stalemate
        }

        if (!should_stop()) {
            HashFlag flag = HASH_ALPHA;
            if (best_score >= beta) flag = HASH_BETA;
            else if (best_score > alpha_orig) flag = HASH_EXACT;
            TT::record(hash, depth, best_score, flag, best_move_for_this_node, ply);
        }

        return best_score;
    }

    void search_worker(Board board, int target_depth, int thread_id, long long search_start_ms, Move* out_best_move) {
        my_thread_id = thread_id;
        local_nodes = 0;
        reported_nodes = 0;

        // Copy root game history into thread-local array.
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
        }
        for (int c = 0; c < 2; ++c)
            for (int f = 0; f < 64; ++f)
                for (int t = 0; t < 64; ++t)
                    history[c][f][t] = 0;

        Move best_move_overall;
        int max_depth = (target_depth > 0) ? std::min(target_depth, MAX_PLY - 2) : (MAX_PLY - 2);
        int last_score = 0;

        MoveGen::MoveList root_moves;
        MoveGen::generate_moves(board, root_moves, false);

        // Filter to legal root moves once (returns null move immediately if mated/stalemated).
        MoveGen::MoveList legal_root_moves;
        for (const Move& m : root_moves) {
            Board copy = board;
            if (copy.make_move(m)) {
                legal_root_moves.push_back(m);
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

            // Lazy SMP diversification: stagger helper threads across depths.
            if (thread_id > 0 && current_depth < max_depth) {
                if (thread_id >= 2 && current_depth == 1) continue;
                if (current_depth >= 2 && ((current_depth + thread_id) & 1) == 0) continue;
            }

            int scores[256];
            for (int i = 0; i < legal_root_moves.count; ++i) {
                const Move& m = legal_root_moves[i];
                scores[i] = mvv_lva(board, m);
                if (!best_move_overall.is_null() && m == best_move_overall) {
                    scores[i] += 100000;
                }
            }
            for (int i = 0; i < legal_root_moves.count; ++i) {
                pick_next_move(legal_root_moves, scores, i);
            }

            int delta = 35;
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

            while (true) {
                best_score = -INF;
                has_move = false;
                failed_high = false;
                pv_length[0] = 0;
                int loop_alpha = alpha;

                for (int i = 0; i < legal_root_moves.count; ++i) {
                    const Move& m = legal_root_moves[i];
                    Board next = board;
                    next.make_move(m);

                    int score;
                    if (i == 0) {
                        score = -alpha_beta(next, current_depth - 1, -beta, -loop_alpha, 1, true, 0);
                    } else {
                        score = -alpha_beta(next, current_depth - 1, -loop_alpha - 1, -loop_alpha, 1, true, 0);
                        if (score > loop_alpha && score < beta) {
                            score = -alpha_beta(next, current_depth - 1, -beta, -loop_alpha, 1, true, 0);
                        }
                    }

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
                    // Break immediately on aspiration fail-high instead of searching with inverted bounds.
                    if (score >= beta) {
                        failed_high = true;
                        break;
                    }
                }

                if (should_stop()) break;

                if (best_score <= alpha && alpha != -INF) {
                    delta *= 2;
                    alpha = (delta > 500) ? -INF : std::max(-INF, last_score - delta);
                    continue;
                }
                if (failed_high && beta != INF) {
                    delta *= 2;
                    beta = (delta > 500) ? INF : std::min(INF, last_score + delta);
                    continue;
                }
                break;
            }

            if (should_stop()) break;

            if (has_move) {
                best_move_overall = best_move_for_depth;
                last_score = best_score;

                if (thread_id == 0) {
                    flush_nodes();
                    long long elapsed_ms = std::max(1LL, current_time_ms() - search_start_ms);
                    long long total_nodes = global_nodes.load(std::memory_order_relaxed);
                    long long nps = (total_nodes * 1000LL) / elapsed_ms;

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
            }
        }

        flush_nodes();

        if (out_best_move) {
            *out_best_move = best_move_overall;
        }
    }

    Move find_best_move(Board& board, int target_depth, long long time_allocated_ms, long long node_limit) {
        stop_flag.store(false, std::memory_order_relaxed);
        global_nodes.store(0, std::memory_order_relaxed);
        global_node_limit.store(node_limit, std::memory_order_relaxed);
        TT::new_search();

        const long long start_ms = current_time_ms();
        if (time_allocated_ms > 0) {
            end_time_ms.store(start_ms + time_allocated_ms, std::memory_order_relaxed);
        } else {
            end_time_ms.store(0, std::memory_order_relaxed);
        }

        Move best_move;
        std::vector<std::thread> workers;
        workers.reserve(NUMBER_OF_THREADS > 1 ? NUMBER_OF_THREADS - 1 : 0);

        for (int i = 1; i < NUMBER_OF_THREADS; ++i) {
            workers.emplace_back([&board, target_depth, i, start_ms]() {
                search_worker(board, target_depth, i, start_ms, nullptr);
            });
        }

        search_worker(board, target_depth, 0, start_ms, &best_move);

        stop_flag.store(true, std::memory_order_relaxed);
        for (auto& w : workers) {
            if (w.joinable()) w.join();
        }

        return best_move;
    }
}
