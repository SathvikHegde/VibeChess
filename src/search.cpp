#include "search.h"
#include "evaluate.h"
#include "movegen.h"
#include "tt.h"
#include <algorithm>
#include <vector>
#include <chrono>
#include <thread>
#include <atomic>

namespace Search {

    const int INF = 32000;
    
    int NUMBER_OF_THREADS = 1;
    
    long long end_time_ms = 0;
    std::atomic<bool> time_is_up(false);
    std::atomic<long long> global_nodes(0);

    long long current_time_ms() {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()
        ).count();
    }

    void check_time() {
        if (end_time_ms > 0) {
            // Using relaxed atomic load to avoid cache thrash
            long long current_nodes = global_nodes.load(std::memory_order_relaxed);
            if (current_nodes % 2048 == 0) {
                if (current_time_ms() >= end_time_ms) {
                    time_is_up.store(true, std::memory_order_relaxed);
                }
            }
        }
    }

    thread_local Move killer_moves[128][2];
    thread_local int history[2][64][64];

    // MVV-LVA scoring for move ordering
    int mvv_lva(const Board& board, const Move& m) {
        if (!m.is_capture() && !m.is_promotion()) return 0;
        
        int victim_score = 0;
        int attacker_score = 0;
        
        Square to = m.to();
        Square from = m.from();
        Color enemy = (board.side_to_move == WHITE) ? BLACK : WHITE;
        
        if (m.is_promotion()) {
            victim_score += 800; // Promotions are highly valuable
        }
        
        // Find victim
        for (int p = PAWN; p <= KING; ++p) {
            if (Bitboards::get_bit(board.pieces[enemy][p], to)) {
                victim_score += Eval::piece_values[p];
                break;
            }
        }
        if (m.flags() == EP_CAPTURE) {
            victim_score += Eval::piece_values[PAWN];
        }
        
        // Find attacker
        for (int p = PAWN; p <= KING; ++p) {
            if (Bitboards::get_bit(board.pieces[board.side_to_move][p], from)) {
                attacker_score = Eval::piece_values[p];
                break;
            }
        }
        
        // MVV-LVA formula
        return victim_score * 10 - attacker_score;
    }

    int quiescence_search(Board& board, int alpha, int beta) {
        global_nodes.fetch_add(1, std::memory_order_relaxed);
        if (time_is_up.load(std::memory_order_relaxed)) return 0;
        check_time();
        
        int alpha_orig = alpha;
        uint64_t hash = TT::generate_hash(board);
        int tt_score;
        Move tt_move;
        
        // Depth 0 ensures we don't accidentally pull main search nodes improperly, 
        // though TT probing logic generally ignores smaller depth hits.
        if (TT::probe(hash, 0, alpha, beta, tt_score, tt_move)) {
            return tt_score;
        }
        
        int stand_pat = Eval::evaluate(board);
        int best_score = stand_pat;
        
        if (stand_pat >= beta) {
            TT::record(hash, 0, stand_pat, HASH_BETA, Move());
            return beta;
        }
        if (alpha < stand_pat) {
            alpha = stand_pat;
        }
        
        std::vector<Move> moves = MoveGen::generate_moves(board);
        std::vector<std::pair<int, Move>> captures;
        
        for (const Move& m : moves) {
            if (m.is_capture() || m.is_promotion()) {
                // --- STATIC EXCHANGE EVALUATION PRUNING ---
                // Only search captures in Quiescence that aren't obviously massive blunders
                if (MoveGen::see_capture(board, m, 0)) {
                    captures.push_back({mvv_lva(board, m), m});
                }
            }
        }
        
        std::sort(captures.begin(), captures.end(), [](const auto& a, const auto& b) {
            return a.first > b.first;
        });
        
        for (const auto& pair : captures) {
            Board next = board;
            if (next.make_move(pair.second)) {
                int score = -quiescence_search(next, -beta, -alpha);
                
                if (score > best_score) {
                    best_score = score;
                }
                if (score >= beta) {
                    TT::record(hash, 0, best_score, HASH_BETA, pair.second);
                    return beta;
                }
                if (score > alpha) {
                    alpha = score;
                }
            }
        }
        
        HashFlag flag = (best_score > alpha_orig) ? HASH_EXACT : HASH_ALPHA;
        TT::record(hash, 0, best_score, flag, Move());
        return alpha;
    }

    int alpha_beta(Board& board, int depth, int alpha, int beta) {
        global_nodes++;
        if (time_is_up) return 0;
        check_time();
        
        int alpha_orig = alpha;
        uint64_t hash = TT::generate_hash(board);
        int tt_score;
        Move tt_move;
        
        if (TT::probe(hash, depth, alpha, beta, tt_score, tt_move)) {
            return tt_score;
        }

        if (depth == 0) {
            int qscore = quiescence_search(board, alpha, beta);
            TT::record(hash, depth, qscore, HASH_EXACT, Move());
            return qscore;
        }

        Square king_sq = board.get_king_square(board.side_to_move);
        Color enemy = (board.side_to_move == WHITE) ? BLACK : WHITE;
        bool in_check = MoveGen::is_square_attacked(board, king_sq, enemy);

        // --- REVERSE FUTILITY PRUNING (RFP) / STATIC NULL MOVE PRUNING ---
        // If we are at a shallow depth and our static evaluation puts us MASSIVELY ahead of beta,
        // it is highly unlikely any tactical sequence will drop us below beta. We can safely prune.
        if (!in_check && depth <= 3 && abs(beta) < INF - 100) {
            int static_eval = Eval::evaluate(board);
            int margin = 75 + depth * 75; // e.g., depth 2 requires +225 points
            if (static_eval - margin >= beta) {
                return static_eval;
            }
        }

        // --- NULL MOVE PRUNING ---
        // Avoid Zugzwang vulnerabilities by ensuring we have pieces other than pawns to move
        if (!in_check && depth >= 3) {
            Bitboard non_pawn_pieces = board.colors[board.side_to_move] 
                                     ^ board.pieces[board.side_to_move][PAWN] 
                                     ^ board.pieces[board.side_to_move][KING];
            if (non_pawn_pieces) {
                Board next = board;
                next.make_null_move();
                int R = (depth > 6) ? 3 : 2;
                int null_score = -alpha_beta(next, depth - 1 - R, -beta, -beta + 1);
                if (time_is_up) return 0;
                
                if (null_score >= beta) {
                    return beta; // Prune branch!
                }
            }
        }

        std::vector<Move> moves = MoveGen::generate_moves(board);
        
        std::vector<std::pair<int, Move>> scored_moves;
        for (const Move& m : moves) {
            int score = 0;
            // Boost TT move if available
            if (tt_move.from() != tt_move.to() && m.to_string() == tt_move.to_string()) {
                score += 1000000;
            } else if (m.is_capture() || m.is_promotion()) {
                score += mvv_lva(board, m) + 500000;
            } else {
                if (depth < 128) {
                    if (m.to_string() == killer_moves[depth][0].to_string()) {
                        score += 50000;
                    } else if (m.to_string() == killer_moves[depth][1].to_string()) {
                        score += 30000;
                    } else {
                        score += history[board.side_to_move][m.from()][m.to()];
                    }
                } else {
                    score += history[board.side_to_move][m.from()][m.to()];
                }
            }
            scored_moves.push_back({score, m});
        }
        
        std::sort(scored_moves.begin(), scored_moves.end(), [](const auto& a, const auto& b) {
            return a.first > b.first;
        });
        
        bool futility_pruning = false;
        int futility_margin[4] = { 0, 150, 300, 500 }; 
        if (depth <= 3 && !in_check && abs(alpha) < INF - 100) {
            if (Eval::evaluate(board) + futility_margin[depth] <= alpha) {
                futility_pruning = true;
            }
        }
        
        int legal_moves = 0;
        int best_score = -INF;
        Move best_move_for_this_node;
        int move_count = 0;
        bool first = true;

        for (const auto& pair : scored_moves) {
            bool is_quiet = !pair.second.is_capture() && !pair.second.is_promotion();
            
            // --- LATE MOVE PRUNING (LMP) ---
            // If we've already searched "enough" moves at a shallow depth, assume the rest are useless
            if (depth <= 4 && !in_check && is_quiet && move_count > (3 + depth * 3)) {
                continue; 
            }
            
            Board next = board; // copy
            if (next.make_move(pair.second)) {
                legal_moves++;
                move_count++;
                
                int extension = 0;
                // --- CHECK EXTENSION ---
                Square enemy_king_sq = next.get_king_square(next.side_to_move);
                if (MoveGen::is_square_attacked(next, enemy_king_sq, board.side_to_move)) {
                    extension = 1;
                }
                
                // --- FUTILITY PRUNING ---
                // If we are futilly behind, skip quiet moves that won't deliver check 
                if (futility_pruning && is_quiet && extension == 0 && best_score > -INF) {
                    if (pair.second.to_string() != tt_move.to_string()) {
                        continue; 
                    }
                }
                
                int new_depth = depth - 1 + extension;
                
                int score;
                // --- LATE MOVE REDUCTION (LMR) ---
                if (depth >= 3 && move_count > 4 && is_quiet && !in_check && extension == 0) {
                    score = -alpha_beta(next, new_depth - 1, -alpha - 1, -alpha);
                    if (score > alpha) {
                        score = -alpha_beta(next, new_depth, -beta, -alpha);
                    }
                } else {
                    if (first) {
                        score = -alpha_beta(next, new_depth, -beta, -alpha);
                        first = false;
                    } else {
                        // --- PRINCIPAL VARIATION SEARCH (PVS) ---
                        score = -alpha_beta(next, new_depth, -alpha - 1, -alpha);
                        if (score > alpha && score < beta) {
                            score = -alpha_beta(next, new_depth, -beta, -alpha);
                        }
                    }
                }
                
                if (time_is_up) return 0;
                if (score > best_score) {
                    best_score = score;
                    best_move_for_this_node = pair.second;
                }
                if (score > alpha) {
                    alpha = score;
                }
                if (alpha >= beta) {
                    break; // Alpha-beta cutoff
                }
            }
        }

        if (legal_moves == 0) {
            if (in_check) {
                return -INF + (100 - depth); 
            } else {
                return 0; // Stalemate
            }
        }

        if (!time_is_up) {
            HashFlag flag = HASH_ALPHA;
            if (best_score >= beta) {
                flag = HASH_BETA;
                // Update Killer and History for quiet moves
                if (!best_move_for_this_node.is_capture() && !best_move_for_this_node.is_promotion()) {
                    if (depth < 128) {
                        if (killer_moves[depth][0].to_string() != best_move_for_this_node.to_string()) {
                            killer_moves[depth][1] = killer_moves[depth][0];
                            killer_moves[depth][0] = best_move_for_this_node;
                        }
                    }
                    history[board.side_to_move][best_move_for_this_node.from()][best_move_for_this_node.to()] += depth * depth;
                }
            } else if (best_score > alpha_orig) {
                flag = HASH_EXACT;
            }
            TT::record(hash, depth, best_score, flag, best_move_for_this_node);
        }

        return best_score;
    }

    void search_worker(Board board, int target_depth, Move* out_best_move) {
        Move best_move_overall;
        int max_depth = (target_depth > 0) ? target_depth : 64;

        for (int i = 0; i < 128; i++) {
            killer_moves[i][0] = Move();
            killer_moves[i][1] = Move();
        }
        for (int c = 0; c < 2; c++)
            for (int f = 0; f < 64; f++)
                for (int t = 0; t < 64; t++)
                    history[c][f][t] = 0;

        int last_score = 0;

        for (int current_depth = 1; current_depth <= max_depth; ++current_depth) {
            std::vector<Move> moves = MoveGen::generate_moves(board);
            
            std::vector<std::pair<int, Move>> scored_moves;
            for (const Move& m : moves) {
                int score = mvv_lva(board, m);
                if (best_move_overall.from() != best_move_overall.to() && m.to_string() == best_move_overall.to_string()) {
                    score += 100000;
                }
                scored_moves.push_back({score, m});
            }
            
            std::sort(scored_moves.begin(), scored_moves.end(), [](const auto& a, const auto& b) {
                return a.first > b.first;
            });
            
            int delta = 35;
            int alpha = -INF;
            int beta = INF;
            if (current_depth >= 4) {
                alpha = std::max(-INF, last_score - delta);
                beta = std::min(INF, last_score + delta);
            }

            int best_score;
            Move best_move_for_depth;
            bool has_move = false;

            while (true) {
                best_score = -INF;
                has_move = false;
                bool first = true;
                int loop_alpha = alpha;

                for (const auto& pair : scored_moves) {
                    Board next = board; // copy
                    if (next.make_move(pair.second)) {
                        int score;
                        if (first) {
                            score = -alpha_beta(next, current_depth - 1, -beta, -loop_alpha);
                            first = false;
                        } else {
                            score = -alpha_beta(next, current_depth - 1, -loop_alpha - 1, -loop_alpha);
                            if (score > loop_alpha && score < beta) {
                                score = -alpha_beta(next, current_depth - 1, -beta, -loop_alpha);
                            }
                        }
                        
                        if (time_is_up) break;

                        if (score > best_score || !has_move) { 
                            best_score = score;
                            best_move_for_depth = pair.second;
                            has_move = true;
                        }
                        if (score > loop_alpha) {
                            loop_alpha = score;
                        }
                    }
                }

                if (time_is_up) break; 

                // --- INCREMENTAL ASPIRATION WINDOW WIDENING ---
                if (best_score <= alpha && alpha != -INF) {
                    delta *= 2;
                    alpha = std::max(-INF, last_score - delta);
                    continue;
                } else if (best_score >= beta && beta != INF) {
                    delta *= 2;
                    beta = std::min(INF, last_score + delta);
                    continue;
                }
                break; // Score successfully landed inside the bracket!
            }

            if (time_is_up) break; 

            if (has_move) {
                best_move_overall = best_move_for_depth;
                last_score = best_score;
            }
        }

        if (out_best_move) {
            *out_best_move = best_move_overall;
        }
    }

    Move find_best_move(Board& board, int target_depth, long long time_allocated_ms) {
        time_is_up.store(false, std::memory_order_relaxed);
        global_nodes.store(0, std::memory_order_relaxed);
        
        if (time_allocated_ms > 0) {
            end_time_ms = current_time_ms() + time_allocated_ms;
        } else {
            end_time_ms = 0;
        }

        Move best_move;
        std::vector<std::thread> workers;
        
        // Spawn helper threads
        for (int i = 1; i < NUMBER_OF_THREADS; i++) {
            workers.emplace_back(std::thread([&, target_depth]() {
                search_worker(board, target_depth, nullptr);
            }));
        }
        
        // Thread 0 execution
        search_worker(board, target_depth, &best_move);
        
        // Wait for all bounds to finish. (Helper threads will break out identical to Thread 0 since time_is_up is shared)
        for (auto& w : workers) {
            if (w.joinable()) w.join();
        }

        return best_move;
    }
}
