#include "evaluate.h"
#include "magic.h"
#include "movegen.h"

namespace Eval {
    // For MVV-LVA compatibility in search.cpp
    extern const int piece_values[6] = { 82, 337, 365, 477, 1025, 20000 };

    const int mg_value[6] = { 82, 337, 365, 477, 1025,  0};
    const int eg_value[6] = { 94, 281, 297, 512,  936,  0};

    // Phase weights for tapering: P=0, N=1, B=1, R=2, Q=4
    const int phase_weights[6] = { 0, 1, 1, 2, 4, 0 };

    // --- MIDDLEGAME Piece-Square Tables ---
    const int mg_pawn[64] = {
         0,  0,  0,  0,  0,  0,  0,  0,
        50, 50, 50, 50, 50, 50, 50, 50,
        10, 10, 20, 30, 30, 20, 10, 10,
         5,  5, 10, 25, 25, 10,  5,  5,
         0,  0,  0, 20, 20,  0,  0,  0,
         5, -5,-10,  0,  0,-10, -5,  5,
         5, 10, 10,-20,-20, 10, 10,  5,
         0,  0,  0,  0,  0,  0,  0,  0
    };
    const int mg_knight[64] = {
        -50,-40,-30,-30,-30,-30,-40,-50,
        -40,-20,  0,  0,  0,  0,-20,-40,
        -30,  0, 10, 15, 15, 10,  0,-30,
        -30,  5, 15, 20, 20, 15,  5,-30,
        -30,  0, 15, 20, 20, 15,  0,-30,
        -30,  5, 10, 15, 15, 10,  5,-30,
        -40,-20,  0,  5,  5,  0,-20,-40,
        -50,-40,-30,-30,-30,-30,-40,-50
    };
    const int mg_bishop[64] = {
        -20,-10,-10,-10,-10,-10,-10,-20,
        -10,  0,  0,  0,  0,  0,  0,-10,
        -10,  0,  5, 10, 10,  5,  0,-10,
        -10,  5,  5, 10, 10,  5,  5,-10,
        -10,  0, 10, 10, 10, 10,  0,-10,
        -10, 10, 10, 10, 10, 10, 10,-10,
        -10,  5,  0,  0,  0,  0,  5,-10,
        -20,-10,-10,-10,-10,-10,-10,-20
    };
    const int mg_rook[64] = {
          0,  0,  0,  0,  0,  0,  0,  0,
          5, 10, 10, 10, 10, 10, 10,  5,
         -5,  0,  0,  0,  0,  0,  0, -5,
         -5,  0,  0,  0,  0,  0,  0, -5,
         -5,  0,  0,  0,  0,  0,  0, -5,
         -5,  0,  0,  0,  0,  0,  0, -5,
         -5,  0,  0,  0,  0,  0,  0, -5,
          0,  0,  0,  5,  5,  0,  0,  0
    };
    const int mg_queen[64] = {
        -20,-10,-10, -5, -5,-10,-10,-20,
        -10,  0,  0,  0,  0,  0,  0,-10,
        -10,  0,  5,  5,  5,  5,  0,-10,
         -5,  0,  5,  5,  5,  5,  0, -5,
          0,  0,  5,  5,  5,  5,  0, -5,
        -10,  5,  5,  5,  5,  5,  0,-10,
        -10,  0,  5,  0,  0,  0,  0,-10,
        -20,-10,-10, -5, -5,-10,-10,-20
    };
    const int mg_king[64] = {
        -30,-40,-40,-50,-50,-40,-40,-30,
        -30,-40,-40,-50,-50,-40,-40,-30,
        -30,-40,-40,-50,-50,-40,-40,-30,
        -30,-40,-40,-50,-50,-40,-40,-30,
        -20,-30,-30,-40,-40,-30,-30,-20,
        -10,-20,-20,-20,-20,-20,-20,-10,
         20, 20,  0,  0,  0,  0, 20, 20,
         20, 30, 10,  0,  0, 10, 30, 20
    };

    // --- ENDGAME Piece-Square Tables ---
    // In endgame, kings must centralize! Pawns must advance!
    const int eg_pawn[64] = {
          0,  0,  0,  0,  0,  0,  0,  0,
         80, 80, 80, 80, 80, 80, 80, 80,
         50, 50, 50, 50, 50, 50, 50, 50,
         30, 30, 30, 30, 30, 30, 30, 30,
         20, 20, 20, 20, 20, 20, 20, 20,
         10, 10, 10, 10, 10, 10, 10, 10,
          0,  0,  0,  0,  0,  0,  0,  0,
          0,  0,  0,  0,  0,  0,  0,  0
    };
    const int eg_knight[64] = {
        -50,-40,-30,-30,-30,-30,-40,-50,
        -40,-20,  0,  0,  0,  0,-20,-40,
        -30,  0, 10, 15, 15, 10,  0,-30,
        -30,  5, 15, 20, 20, 15,  5,-30,
        -30,  0, 15, 20, 20, 15,  0,-30,
        -30,  5, 10, 15, 15, 10,  5,-30,
        -40,-20,  0,  5,  5,  0,-20,-40,
        -50,-40,-30,-30,-30,-30,-40,-50
    };
    const int eg_bishop[64] = {
        -20,-10,-10,-10,-10,-10,-10,-20,
        -10,  0,  0,  0,  0,  0,  0,-10,
        -10,  0,  5, 10, 10,  5,  0,-10,
        -10,  5,  5, 10, 10,  5,  5,-10,
        -10,  0, 10, 10, 10, 10,  0,-10,
        -10, 10, 10, 10, 10, 10, 10,-10,
        -10,  5,  0,  0,  0,  0,  5,-10,
        -20,-10,-10,-10,-10,-10,-10,-20
    };
    const int eg_rook[64] = {
          0,  0,  0,  0,  0,  0,  0,  0,
          5, 10, 10, 10, 10, 10, 10,  5,
         -5,  0,  0,  0,  0,  0,  0, -5,
         -5,  0,  0,  0,  0,  0,  0, -5,
         -5,  0,  0,  0,  0,  0,  0, -5,
         -5,  0,  0,  0,  0,  0,  0, -5,
         -5,  0,  0,  0,  0,  0,  0, -5,
          0,  0,  0,  5,  5,  0,  0,  0
    };
    const int eg_queen[64] = {
        -20,-10,-10, -5, -5,-10,-10,-20,
        -10,  0,  0,  0,  0,  0,  0,-10,
        -10,  0,  5,  5,  5,  5,  0,-10,
         -5,  0,  5,  5,  5,  5,  0, -5,
          0,  0,  5,  5,  5,  5,  0, -5,
        -10,  5,  5,  5,  5,  5,  0,-10,
        -10,  0,  5,  0,  0,  0,  0,-10,
        -20,-10,-10, -5, -5,-10,-10,-20
    };
    // The King charges the center in the endgame!
    const int eg_king[64] = {
        -50,-40,-30,-20,-20,-30,-40,-50,
        -30,-20,-10,  0,  0,-10,-20,-30,
        -30,-10, 20, 30, 30, 20,-10,-30,
        -30,-10, 30, 40, 40, 30,-10,-30,
        -30,-10, 30, 40, 40, 30,-10,-30,
        -30,-10, 20, 30, 30, 20,-10,-30,
        -30,-30,  0,  0,  0,  0,-30,-30,
        -50,-30,-30,-30,-30,-30,-30,-50
    };

    const int* mg_psts[6] = { mg_pawn, mg_knight, mg_bishop, mg_rook, mg_queen, mg_king };
    const int* eg_psts[6] = { eg_pawn, eg_knight, eg_bishop, eg_rook, eg_queen, eg_king };

    // --- Pawn Structure Masks ---
    Bitboard file_masks[8];
    Bitboard adjacent_files_masks[8];
    Bitboard passed_pawn_masks[2][64];

    bool initialized_masks = false;

    void init_pawn_masks() {
        for (int f = 0; f < 8; ++f) {
            file_masks[f] = 0x0101010101010101ULL << f;
            adjacent_files_masks[f] = 0;
            if (f > 0) adjacent_files_masks[f] |= file_masks[f - 1];
            if (f < 7) adjacent_files_masks[f] |= file_masks[f + 1];
        }

        for (int sq = 0; sq < 64; ++sq) {
            int r = Types::rank_of(static_cast<Square>(sq));
            int f = Types::file_of(static_cast<Square>(sq));

            passed_pawn_masks[WHITE][sq] = 0;
            passed_pawn_masks[BLACK][sq] = 0;

            for (int rr = r + 1; rr < 8; ++rr) {
                passed_pawn_masks[WHITE][sq] |= (1ULL << (rr * 8 + f));
                if (f > 0) passed_pawn_masks[WHITE][sq] |= (1ULL << (rr * 8 + (f - 1)));
                if (f < 7) passed_pawn_masks[WHITE][sq] |= (1ULL << (rr * 8 + (f + 1)));
            }

            for (int rr = 0; rr < r; ++rr) {
                passed_pawn_masks[BLACK][sq] |= (1ULL << (rr * 8 + f));
                if (f > 0) passed_pawn_masks[BLACK][sq] |= (1ULL << (rr * 8 + (f - 1)));
                if (f < 7) passed_pawn_masks[BLACK][sq] |= (1ULL << (rr * 8 + (f + 1)));
            }
        }
        initialized_masks = true;
    }

    int evaluate(const Board& board) {
        if (!initialized_masks) init_pawn_masks();

        int mg_score = 0;
        int eg_score = 0;
        int game_phase = 0;
        
        Bitboard white_pawns = board.pieces[WHITE][PAWN];
        Bitboard black_pawns = board.pieces[BLACK][PAWN];
        
        for (int color = 0; color < 2; ++color) {
            Color us = static_cast<Color>(color);
            int sign = (us == WHITE) ? 1 : -1;
            
            for (int p = 0; p < 6; ++p) {
                Bitboard pieces = board.pieces[us][p];
                
                // --- BISHOP PAIR BONUS ---
                if (p == BISHOP && Bitboards::count_bits(pieces) >= 2) {
                    mg_score += sign * 50;
                    eg_score += sign * 50;
                }
                
                while (pieces) {
                    int sq = Bitboards::pop_lsb(pieces);
                    // Arrays are written visually (Rank 8 at index 0). 
                    // So White (A1=0) must be flipped to index 56. Black (A7=48) maps cleanly to index 48.
                    int pst_sq = (us == WHITE) ? (sq ^ 56) : sq;
                    
                    mg_score += sign * (mg_value[p] + mg_psts[p][pst_sq]);
                    eg_score += sign * (eg_value[p] + eg_psts[p][pst_sq]);
                    game_phase += phase_weights[p];

                    // --- Pawn Structure Evaluation ---
                    if (p == PAWN) {
                        int f = Types::file_of(static_cast<Square>(sq));
                        Bitboard our_pawns = (us == WHITE) ? white_pawns : black_pawns;
                        Bitboard enemy_pawns = (us == WHITE) ? black_pawns : white_pawns;
                        
                        // Doubled Pawn Penalty
                        if (Bitboards::count_bits(our_pawns & file_masks[f]) > 1) {
                            mg_score += sign * -10;
                            eg_score += sign * -10;
                        }

                        // Isolated Pawn Penalty
                        if ((our_pawns & adjacent_files_masks[f]) == 0) {
                            mg_score += sign * -20;
                            eg_score += sign * -20;
                        }

                        // Passed Pawn Reward
                        if ((enemy_pawns & passed_pawn_masks[us][sq]) == 0) {
                            int r = Types::rank_of(static_cast<Square>(sq));
                            int relative_rank = (us == WHITE) ? r : (7 - r);
                            mg_score += sign * (relative_rank * 10);
                            eg_score += sign * (relative_rank * relative_rank * 5); 
                        }
                    } else if (p == ROOK) {
                        int f = Types::file_of(static_cast<Square>(sq));
                        Bitboard our_pawns = (us == WHITE) ? white_pawns : black_pawns;
                        Bitboard enemy_pawns = (us == WHITE) ? black_pawns : white_pawns;
                        
                        // Semi-open file
                        if ((our_pawns & file_masks[f]) == 0) {
                            mg_score += sign * 15;
                            eg_score += sign * 15;
                            // Fully-open file
                            if ((enemy_pawns & file_masks[f]) == 0) {
                                mg_score += sign * 15; // +30 total
                                eg_score += sign * 15;
                            }
                        }
                        
                        // 7th Rank (Pig on the 7th!)
                        int r = Types::rank_of(static_cast<Square>(sq));
                        if ((us == WHITE && r == 6) || (us == BLACK && r == 1)) {
                            mg_score += sign * 30;
                            // It's dramatically more powerful in the endgame! 
                            eg_score += sign * 50;
                        }
                        
                        Bitboard blockers = board.colors[WHITE] | board.colors[BLACK];
                        Bitboard attacks = MoveGen::get_rook_attacks(static_cast<Square>(sq), blockers);
                        int mobility = Bitboards::count_bits(attacks & ~board.colors[us]);
                        mg_score += sign * (mobility * 2);
                        eg_score += sign * (mobility * 3);
                    } else if (p == KNIGHT || p == BISHOP) {
                        // --- Piece Mobility ---
                        // A simple pseudo-mobility bonus based on Popcount of attacks!
                        Bitboard blockers = board.colors[WHITE] | board.colors[BLACK];
                        Bitboard attacks;
                        if (p == KNIGHT) attacks = MoveGen::knight_attacks[sq]; // Assuming no blockers needed
                        else attacks = MoveGen::get_bishop_attacks(static_cast<Square>(sq), blockers);
                        
                        int mobility = Bitboards::count_bits(attacks & ~board.colors[us]);
                        mg_score += sign * (mobility * 4);
                        eg_score += sign * (mobility * 4);
                    }
                }
            }
            
            // --- King Safety Evaluation ---
            int king_sq = board.get_king_square(static_cast<Color>(color));
            int kf = Types::file_of(static_cast<Square>(king_sq));
            
            Bitboard enemy_rooks = board.pieces[color == WHITE ? BLACK : WHITE][ROOK] | board.pieces[color == WHITE ? BLACK : WHITE][QUEEN];
            
            // If King is on an open or semi-open file, and enemy has heavy pieces, heavily penalize in Middlegame!
            Bitboard our_pawns = board.pieces[color][PAWN];
            if ((our_pawns & file_masks[kf]) == 0 && enemy_rooks) {
                // Open file directly in front of the King!
                mg_score += sign * -60;
            } else if (Bitboards::count_bits(our_pawns & file_masks[kf]) == 1 && enemy_rooks) {
                // Semi-open (enemy pawns absent but we have one, or maybe our pawn moved far)
                // Just penalize lack of pawn shield slightly.
                mg_score += sign * -15;
            }

            if (kf > 0 && (our_pawns & file_masks[kf - 1]) == 0 && enemy_rooks) {
                mg_score += sign * -30; // Missing adjacent pawn shield
            }
            if (kf < 7 && (our_pawns & file_masks[kf + 1]) == 0 && enemy_rooks) {
                mg_score += sign * -30; // Missing adjacent pawn shield
            }
        }
        
        if (game_phase > 24) game_phase = 24; // Cap phase to max 24
        
        // Taper evaluation based on phase progress
        int eval = (mg_score * game_phase + eg_score * (24 - game_phase)) / 24;
        
        // NegaMax paradigm returns score relative to side to move
        return (board.side_to_move == WHITE) ? eval : -eval;
    }
}
