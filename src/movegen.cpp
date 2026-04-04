#include "movegen.h"
#include "magic.h"
#include "board.h"
#include "evaluate.h"
#include <iostream>

namespace MoveGen {
    Bitboard pawn_attacks[2][64];
    Bitboard knight_attacks[64];
    Bitboard king_attacks[64];

    const Bitboard NOT_A_FILE = 0xfefefefefefefefeULL;
    const Bitboard NOT_H_FILE = 0x7f7f7f7f7f7f7f7fULL;
    const Bitboard NOT_AB_FILE = 0xfcfcfcfcfcfcfcfcULL;
    const Bitboard NOT_GH_FILE = 0x3f3f3f3f3f3f3f3fULL;

    void init() {
        for (int sq = 0; sq < 64; ++sq) {
            Bitboard bb = 1ULL << sq;
            
            pawn_attacks[WHITE][sq] = ((bb << 7) & NOT_H_FILE) | ((bb << 9) & NOT_A_FILE);
            pawn_attacks[BLACK][sq] = ((bb >> 9) & NOT_H_FILE) | ((bb >> 7) & NOT_A_FILE);

            Bitboard n = 0;
            n |= (bb << 17) & NOT_A_FILE;   
            n |= (bb << 15) & NOT_H_FILE;   
            n |= (bb >> 15) & NOT_A_FILE;   
            n |= (bb >> 17) & NOT_H_FILE;   
            n |= (bb << 10) & NOT_AB_FILE;  
            n |= (bb << 6)  & NOT_GH_FILE;  
            n |= (bb >> 6)  & NOT_AB_FILE;  
            n |= (bb >> 10) & NOT_GH_FILE;  
            knight_attacks[sq] = n;

            Bitboard k = 0;
            k |= (bb << 8); 
            k |= (bb >> 8); 
            k |= (bb << 1) & NOT_A_FILE; 
            k |= (bb >> 1) & NOT_H_FILE; 
            k |= (bb << 9) & NOT_A_FILE; 
            k |= (bb << 7) & NOT_H_FILE; 
            k |= (bb >> 7) & NOT_A_FILE; 
            k |= (bb >> 9) & NOT_H_FILE; 
            king_attacks[sq] = k;
        }
    }

    Bitboard get_bishop_attacks(Square sq, Bitboard blockers) {
        return Magics::get_bishop_attacks(sq, blockers);
    }

    Bitboard get_rook_attacks(Square sq, Bitboard blockers) {
        return Magics::get_rook_attacks(sq, blockers);
    }

    Bitboard get_queen_attacks(Square sq, Bitboard blockers) {
        return Magics::get_bishop_attacks(sq, blockers) | Magics::get_rook_attacks(sq, blockers);
    }

    void add_pawn_moves(std::vector<Move>& moves, Square from, Square to, uint16_t flags) {
        // Check for promotion (rank 0 or 7)
        int rank = Types::rank_of(to);
        if (rank == 0 || rank == 7) {
            bool is_cap = (flags & CAPTURE) != 0;
            moves.push_back(Move(from, to, is_cap ? QUEEN_PROMO_CAPTURE : QUEEN_PROMOTION));
            moves.push_back(Move(from, to, is_cap ? ROOK_PROMO_CAPTURE : ROOK_PROMOTION));
            moves.push_back(Move(from, to, is_cap ? BISHOP_PROMO_CAPTURE : BISHOP_PROMOTION));
            moves.push_back(Move(from, to, is_cap ? KNIGHT_PROMO_CAPTURE : KNIGHT_PROMOTION));
        } else {
            moves.push_back(Move(from, to, flags));
        }
    }

    std::vector<Move> generate_moves(const Board& board) {
        std::vector<Move> moves;
        moves.reserve(256); // Pre-allocate to avoid re-allocations
        
        Color us = board.side_to_move;
        Color them = (us == WHITE) ? BLACK : WHITE;
        Bitboard our_pieces = board.colors[us];
        Bitboard their_pieces = board.colors[them];
        Bitboard occupied = board.all_pieces;
        Bitboard empty = ~occupied;

        // --- PAWNS ---
        Bitboard pawns = board.pieces[us][PAWN];
        while (pawns) {
            int from_sq = Bitboards::pop_lsb(pawns);
            Square from = static_cast<Square>(from_sq);

            // Single Push
            int push_offset = (us == WHITE) ? 8 : -8;
            int double_push_offset = (us == WHITE) ? 16 : -16;
            int start_rank = (us == WHITE) ? 1 : 6;
            
            Square single_push_sq = static_cast<Square>(from_sq + push_offset);
            if (Bitboards::get_bit(empty, single_push_sq)) {
                add_pawn_moves(moves, from, single_push_sq, QUIET_MOVE);
                
                // Double Push
                if (Types::rank_of(from) == start_rank) {
                    Square double_push_sq = static_cast<Square>(from_sq + double_push_offset);
                    if (Bitboards::get_bit(empty, double_push_sq)) {
                        moves.push_back(Move(from, double_push_sq, DOUBLE_PAWN_PUSH));
                    }
                }
            }

            // Captures
            Bitboard attacks = pawn_attacks[us][from_sq] & their_pieces;
            while (attacks) {
                int to_sq = Bitboards::pop_lsb(attacks);
                add_pawn_moves(moves, from, static_cast<Square>(to_sq), CAPTURE);
            }

            // En Passant
            if (board.en_passant != NO_SQUARE) {
                Bitboard ep_bb = 1ULL << board.en_passant;
                if (pawn_attacks[us][from_sq] & ep_bb) {
                    moves.push_back(Move(from, board.en_passant, EP_CAPTURE));
                }
            }
        }

        // --- KNIGHTS ---
        Bitboard knights = board.pieces[us][KNIGHT];
        while (knights) {
            int from_sq = Bitboards::pop_lsb(knights);
            Square from = static_cast<Square>(from_sq);
            Bitboard attacks = knight_attacks[from_sq] & ~our_pieces;
            while (attacks) {
                int to_sq = Bitboards::pop_lsb(attacks);
                Square to = static_cast<Square>(to_sq);
                uint16_t flags = Bitboards::get_bit(their_pieces, to) ? CAPTURE : QUIET_MOVE;
                moves.push_back(Move(from, to, flags));
            }
        }

        // --- BISHOPS ---
        Bitboard bishops = board.pieces[us][BISHOP];
        while (bishops) {
            int from_sq = Bitboards::pop_lsb(bishops);
            Square from = static_cast<Square>(from_sq);
            Bitboard attacks = get_bishop_attacks(from, occupied) & ~our_pieces;
            while (attacks) {
                int to_sq = Bitboards::pop_lsb(attacks);
                Square to = static_cast<Square>(to_sq);
                uint16_t flags = Bitboards::get_bit(their_pieces, to) ? CAPTURE : QUIET_MOVE;
                moves.push_back(Move(from, to, flags));
            }
        }

        // --- ROOKS ---
        Bitboard rooks = board.pieces[us][ROOK];
        while (rooks) {
            int from_sq = Bitboards::pop_lsb(rooks);
            Square from = static_cast<Square>(from_sq);
            Bitboard attacks = get_rook_attacks(from, occupied) & ~our_pieces;
            while (attacks) {
                int to_sq = Bitboards::pop_lsb(attacks);
                Square to = static_cast<Square>(to_sq);
                uint16_t flags = Bitboards::get_bit(their_pieces, to) ? CAPTURE : QUIET_MOVE;
                moves.push_back(Move(from, to, flags));
            }
        }

        // --- QUEENS ---
        Bitboard queens = board.pieces[us][QUEEN];
        while (queens) {
            int from_sq = Bitboards::pop_lsb(queens);
            Square from = static_cast<Square>(from_sq);
            Bitboard attacks = get_queen_attacks(from, occupied) & ~our_pieces;
            while (attacks) {
                int to_sq = Bitboards::pop_lsb(attacks);
                Square to = static_cast<Square>(to_sq);
                uint16_t flags = Bitboards::get_bit(their_pieces, to) ? CAPTURE : QUIET_MOVE;
                moves.push_back(Move(from, to, flags));
            }
        }

        // --- KING ---
        Bitboard kings = board.pieces[us][KING];
        while (kings) {
            int from_sq = Bitboards::pop_lsb(kings);
            Square from = static_cast<Square>(from_sq);
            Bitboard attacks = king_attacks[from_sq] & ~our_pieces;
            while (attacks) {
                int to_sq = Bitboards::pop_lsb(attacks);
                Square to = static_cast<Square>(to_sq);
                uint16_t flags = Bitboards::get_bit(their_pieces, to) ? CAPTURE : QUIET_MOVE;
                moves.push_back(Move(from, to, flags));
            }

            // --- CASTLING ---
            // Note: Pseudolegal move generation doesn't check if the king crosses an attacked square,
            // we will filter illegal moves later in `make_move`. But we do check if squares are empty.
            if (us == WHITE) {
                if ((board.castling_rights & 1) && !Bitboards::get_bit(occupied, F1) && !Bitboards::get_bit(occupied, G1)) {
                    moves.push_back(Move(E1, G1, KING_CASTLE));
                }
                if ((board.castling_rights & 2) && !Bitboards::get_bit(occupied, D1) && !Bitboards::get_bit(occupied, C1) && !Bitboards::get_bit(occupied, B1)) {
                    moves.push_back(Move(E1, C1, QUEEN_CASTLE));
                }
            } else {
                if ((board.castling_rights & 4) && !Bitboards::get_bit(occupied, F8) && !Bitboards::get_bit(occupied, G8)) {
                    moves.push_back(Move(E8, G8, KING_CASTLE));
                }
                if ((board.castling_rights & 8) && !Bitboards::get_bit(occupied, D8) && !Bitboards::get_bit(occupied, C8) && !Bitboards::get_bit(occupied, B8)) {
                    moves.push_back(Move(E8, C8, QUEEN_CASTLE));
                }
            }
        }

        return moves;
    }

    bool is_square_attacked(const Board& board, Square sq, Color by_color) {
        // To check if 'sq' is attacked by 'by_color', we "stand" on 'sq' as the opposite color 
        // and see if we hit 'by_color' pieces.
        Color us_standing_on_sq = (by_color == WHITE) ? BLACK : WHITE;
        
        if (pawn_attacks[us_standing_on_sq][sq] & board.pieces[by_color][PAWN]) return true;
        if (knight_attacks[sq] & board.pieces[by_color][KNIGHT]) return true;
        if (king_attacks[sq] & board.pieces[by_color][KING]) return true;

        Bitboard bq = board.pieces[by_color][BISHOP] | board.pieces[by_color][QUEEN];
        if (bq && (get_bishop_attacks(sq, board.all_pieces) & bq)) return true;

        Bitboard rq = board.pieces[by_color][ROOK] | board.pieces[by_color][QUEEN];
        if (rq && (get_rook_attacks(sq, board.all_pieces) & rq)) return true;

        return false;
    }

    uint64_t perft(Board& board, int depth) {
        if (depth == 0) return 1ULL;
        
        std::vector<Move> moves = generate_moves(board);
        uint64_t nodes = 0;
        
        // At depth 1, we don't need to actually play the move and recursively go deeper, 
        // we just verify if the move leaves the king in check.
        // But for absolute correctness in a simple engine, let's just make the move.
        for (const Move& m : moves) {
            Board next = board; // copy the state
            if (next.make_move(m)) {
                nodes += perft(next, depth - 1);
            }
        }
        return nodes;
    }

    bool see_capture(const Board& board, const Move& move, int threshold) {
        if (!move.is_capture()) return true;

        Square to = move.to();
        Square from = move.from();
        
        Color enemy = (board.side_to_move == WHITE) ? BLACK : WHITE;
        PieceType victim = NO_PIECE_TYPE;
        for (int p = 0; p <= 5; ++p) {
            if (Bitboards::get_bit(board.pieces[enemy][p], to)) {
                victim = static_cast<PieceType>(p); break;
            }
        }
        
        PieceType attacker = NO_PIECE_TYPE;
        for (int p = 0; p <= 5; ++p) {
            if (Bitboards::get_bit(board.pieces[board.side_to_move][p], from)) {
                attacker = static_cast<PieceType>(p); break;
            }
        }
        
        if (victim == NO_PIECE_TYPE && move.flags() != EP_CAPTURE) return true;
        
        int initial_gain = (move.flags() == EP_CAPTURE) ? Eval::piece_values[PAWN] : Eval::piece_values[victim];
        if (move.is_promotion()) initial_gain += Eval::piece_values[QUEEN] - Eval::piece_values[PAWN]; 
        
        if (initial_gain - Eval::piece_values[attacker] >= threshold) {
            return true;
        }
        
        Bitboard pawns = board.pieces[enemy][PAWN];
        Bitboard pawn_defenders = (enemy == WHITE) ? MoveGen::pawn_attacks[BLACK][to] : MoveGen::pawn_attacks[WHITE][to];
        if ((pawns & pawn_defenders) != 0 && initial_gain < Eval::piece_values[attacker]) {
            return false;
        }

        return true; 
    }
}
