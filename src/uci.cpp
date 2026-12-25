#include "uci.h"
#include "board.h"
#include "movegen.h"
#include "search.h"
#include "tt.h"
#include <algorithm>
#include <cstddef>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace UCI {

    static Move parse_move(Board& board, const std::string& move_str) {
        MoveGen::MoveList moves;
        MoveGen::generate_moves(board, moves, false);
        for (const Move& m : moves) {
            if (m.to_string() == move_str) {
                Board copy = board;
                if (copy.make_move(m)) {
                    return m;
                }
            }
        }
        return Move();
    }

    static void join_search(std::thread& search_thread, bool request_stop) {
        if (request_stop) {
            Search::stop();
        }
        if (search_thread.joinable()) {
            search_thread.join();
        }
    }

    static std::string trim_copy(const std::string& s) {
        size_t start = s.find_first_not_of(" \t\r\n");
        if (start == std::string::npos) return "";
        size_t end = s.find_last_not_of(" \t\r\n");
        return s.substr(start, end - start + 1);
    }

    void loop() {
        Board board;
        board.load_fen(Board::START_FEN);
        std::vector<uint64_t> game_history;
        game_history.push_back(board.hash);
        std::thread search_thread;

        std::string line;
        while (std::getline(std::cin, line)) {
            std::istringstream iss(line);
            std::string command;
            if (!(iss >> command)) continue;

            if (command == "uci") {
                std::cout << "id name VibeChess" << std::endl;
                std::cout << "id author Antigravity" << std::endl;
                std::cout << "option name Threads type spin default 1 min 1 max 128" << std::endl;
                std::cout << "option name Hash type spin default 16 min 1 max 1024" << std::endl;
                std::cout << "option name Clear Hash type button" << std::endl;
                std::cout << "uciok" << std::endl;
            } else if (command == "isready") {
                std::cout << "readyok" << std::endl;
            } else if (command == "stop") {
                join_search(search_thread, true);
            } else if (command == "ucinewgame") {
                join_search(search_thread, true);
                board.load_fen(Board::START_FEN);
                game_history.clear();
                game_history.push_back(board.hash);
                TT::clear();
            } else if (command == "setoption") {
                join_search(search_thread, true);
                std::string token;
                if (!(iss >> token) || token != "name") continue;

                std::string opt_name;
                bool has_value = false;
                while (iss >> token) {
                    if (token == "value") {
                        has_value = true;
                        break;
                    }
                    if (!opt_name.empty()) opt_name += " ";
                    opt_name += token;
                }
                opt_name = trim_copy(opt_name);

                if (opt_name == "Threads" && has_value) {
                    int t = 1;
                    if (iss >> t) {
                        Search::NUMBER_OF_THREADS = std::clamp(t, 1, 128);
                    }
                } else if (opt_name == "Hash" && has_value) {
                    int mb = 16;
                    if (iss >> mb) {
                        TT::resize(static_cast<size_t>(std::clamp(mb, 1, 1024)));
                    }
                } else if (opt_name == "Clear Hash") {
                    TT::clear();
                }
            } else if (command == "position") {
                join_search(search_thread, true);
                std::string sub_cmd;
                if (!(iss >> sub_cmd)) continue;

                Board next_board = board;
                bool loaded = false;
                std::string moves_token;

                if (sub_cmd == "startpos") {
                    loaded = next_board.load_fen(Board::START_FEN);
                    iss >> moves_token;
                } else if (sub_cmd == "fen") {
                    std::string fen;
                    std::string token;
                    while (iss >> token && token != "moves") {
                        if (!fen.empty()) fen += " ";
                        fen += token;
                    }
                    loaded = next_board.load_fen(fen);
                    moves_token = token;
                }

                if (!loaded) {
                    std::cout << "info string Error: invalid FEN" << std::endl;
                    continue;
                }

                board = next_board;
                game_history.clear();
                game_history.push_back(board.hash);

                if (moves_token == "moves") {
                    std::string move_str;
                    while (iss >> move_str) {
                        Move m = parse_move(board, move_str);
                        if (!m.is_null()) {
                            board.make_move(m);
                            game_history.push_back(board.hash);
                        } else {
                            std::cout << "info string Error: illegal move " << move_str << std::endl;
                            break;
                        }
                    }
                }
            } else if (command == "go") {
                join_search(search_thread, true);

                int depth = 0;
                long long hard_time = -1;
                long long soft_time = -1;
                long long node_limit = -1;
                int wtime = 0, btime = 0, movetime = 0;
                int winc = 0, binc = 0, movestogo = 0;
                bool infinite = false;

                std::string token;
                while (iss >> token) {
                    if (token == "depth") iss >> depth;
                    else if (token == "wtime") iss >> wtime;
                    else if (token == "btime") iss >> btime;
                    else if (token == "movetime") iss >> movetime;
                    else if (token == "winc") iss >> winc;
                    else if (token == "binc") iss >> binc;
                    else if (token == "movestogo") iss >> movestogo;
                    else if (token == "nodes") iss >> node_limit;
                    else if (token == "infinite") infinite = true;
                }

                if (infinite) {
                    hard_time = -1;
                    soft_time = -1;
                    depth = 0;
                } else if (movetime > 0) {
                    hard_time = std::max(10LL, static_cast<long long>(movetime) - 25LL);
                    soft_time = -1;
                } else if (wtime > 0 || btime > 0) {
                    int my_time = (board.side_to_move == WHITE) ? wtime : btime;
                    int my_inc = (board.side_to_move == WHITE) ? winc : binc;
                    int divider = (movestogo > 0) ? std::max(1, movestogo + 1) : 28;
                    long long overhead = std::min<long long>(15, std::max(4, my_time / 16));
                    long long max_alloc = std::max(1LL, static_cast<long long>(my_time) - overhead);
                    long long base_alloc = (my_time / divider) + (my_inc * 3 / 4) - overhead;
                    soft_time = std::clamp(base_alloc, 1LL, max_alloc);
                    hard_time = std::clamp(std::max(soft_time * 3, base_alloc + my_time / 15), 1LL, max_alloc);
                } else if (depth == 0 && node_limit <= 0) {
                    depth = 6; // Default fallback when no limit is given
                }

                Board search_board = board;
                std::vector<uint64_t> search_history = game_history;
                search_thread = std::thread([search_board, search_history, depth, hard_time, soft_time, node_limit]() mutable {
                    Search::set_position_history(search_history);
                    Move best_move = Search::find_best_move(search_board, depth, hard_time, node_limit, soft_time, false);
                    std::cout << "bestmove " << best_move.to_string() << std::endl;
                });
            } else if (command == "bench") {
                join_search(search_thread, true);
                int depth = 9;
                if (iss >> depth && depth < 1) depth = 9;
                Search::bench(depth);
            } else if (command == "perft") {
                join_search(search_thread, true);
                int depth = 1;
                if (!(iss >> depth) || depth < 0) depth = 1;
                Board copy = board;
                uint64_t nodes = MoveGen::perft(copy, depth);
                std::cout << "perft " << depth << " " << nodes << std::endl;
            } else if (command == "quit") {
                join_search(search_thread, true);
                break;
            } else if (command == "d") {
                join_search(search_thread, true);
                board.print();
            }
        }

        join_search(search_thread, true);
    }
}
