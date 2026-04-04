#include "uci.h"
#include "board.h"
#include "movegen.h"
#include "search.h"
#include <iostream>
#include <string>
#include <sstream>
#include <vector>
#include <fstream>

namespace UCI {

    Move parse_move(Board& board, const std::string& move_str) {
        std::vector<Move> moves = MoveGen::generate_moves(board);
        for (const Move& m : moves) {
            if (m.to_string() == move_str) {
                // Ensure it's not a pseudo-legal move that leaves King in check
                Board copy = board;
                if (copy.make_move(m)) {
                    return m;
                }
            }
        }
        return Move(); // Returns an empty move where from == to == A1 (0)
    }

    void loop() {
        Board board;
        board.load_fen(Board::START_FEN);
        std::ofstream log("vibe_uci.log");

        std::string line;
        while (std::getline(std::cin, line)) {
            log << "RECV: " << line << std::endl;
            std::istringstream iss(line);
            std::string command;
            iss >> command;

            if (command == "uci") {
                std::cout << "id name VibeChess" << std::endl;
                std::cout << "id author Antigravity" << std::endl;
                std::cout << "option name Threads type spin default 1 min 1 max 128" << std::endl;
                std::cout << "uciok" << std::endl;
                log << "SEND: id/uciok" << std::endl;
            } else if (command == "isready") {
                std::cout << "readyok" << std::endl;
                log << "SEND: readyok" << std::endl;
            } else if (command == "ucinewgame") {
                board.load_fen(Board::START_FEN);
            } else if (command == "setoption") {
                std::string token;
                iss >> token; // "name"
                std::string opt_name;
                iss >> opt_name;
                if (opt_name == "Threads") {
                    iss >> token; // "value"
                    int t; 
                    if (iss >> t && t > 0 && t <= 128) {
                        Search::NUMBER_OF_THREADS = t;
                        log << "SET_THREADS: " << t << std::endl;
                    }
                }
            } else if (command == "position") {
                std::string sub_cmd;
                iss >> sub_cmd;
                if (sub_cmd == "startpos") {
                    board.load_fen(Board::START_FEN);
                    iss >> sub_cmd; // Grab the "moves" token if it exists
                } else if (sub_cmd == "fen") {
                    std::string fen = "", token;
                    while (iss >> token && token != "moves") {
                        fen += token + " ";
                    }
                    board.load_fen(fen);
                    sub_cmd = token; // Either "moves" or nothing
                }

                if (sub_cmd == "moves") {
                    std::string move_str;
                    while (iss >> move_str) {
                        Move m = parse_move(board, move_str);
                        if (m.from() != m.to()) { // Valid move check
                            board.make_move(m);
                        }
                    }
                }
            } else if (command == "go") {
                int depth = 0; // 0 implies we search infinitely until time is up
                long long time_allocated = -1;
                int wtime = 0, btime = 0, movetime = 0;
                int winc = 0, binc = 0;
                
                std::string token;
                while (iss >> token) {
                    // standard uci tokens followed by an integer
                    if (token == "depth") iss >> depth;
                    else if (token == "wtime") iss >> wtime;
                    else if (token == "btime") iss >> btime;
                    else if (token == "movetime") iss >> movetime;
                    else if (token == "winc") iss >> winc;
                    else if (token == "binc") iss >> binc;
                }
                
                if (movetime > 0) {
                    time_allocated = movetime - 50; // buffer
                    if (time_allocated < 10) time_allocated = 10;
                } else if (wtime > 0 || btime > 0) {
                    int my_time = (board.side_to_move == WHITE) ? wtime : btime;
                    int my_inc = (board.side_to_move == WHITE) ? winc : binc;
                    
                    time_allocated = (my_time / 40) + (my_inc / 2) - 50; 
                    if (time_allocated < 50) time_allocated = 50;
                    if (time_allocated > my_time) time_allocated = my_time - 50;
                    if (time_allocated <= 0) time_allocated = 10;
                } else if (depth == 0) {
                    depth = 5; // Unbound fallback
                }
                
                log << "SEARCH_START: depth=" << depth << " time=" << time_allocated << std::endl;
                Move best_move = Search::find_best_move(board, depth, time_allocated);
                std::cout << "bestmove " << best_move.to_string() << std::endl;
                log << "SEND: bestmove " << best_move.to_string() << std::endl;

            } else if (command == "quit") {
                break;
            } else if (command == "d") {
                // Debugging command to print the board visually
                board.print();
            }
        }
    }
}
