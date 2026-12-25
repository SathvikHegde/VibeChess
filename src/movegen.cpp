#include "movegen.h"
#include "magic.h"
#include "board.h"
#include "evaluate.h"
#include <algorithm>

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

    static inline void add_pawn_moves(MoveList& moves, Square from, Square to, uint16_t flags) {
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

    void generate_moves(const Board& board, MoveList& moves, GenMode mode) {
        moves.clear();

        const bool gen_caps = (mode != GEN_QUIETS);
        const bool gen_quiets = (mode != GEN_CAPTURES);

        Color us = board.side_to_move;
        Color them = (us == WHITE) ? BLACK : WHITE;
        Bitboard our_pieces = board.colors[us];
        Bitboard their_pieces = board.colors[them];
        Bitboard occupied = board.all_pieces;
        Bitboard empty = ~occupied;
        Bitboard targets = (mode == GEN_CAPTURES) ? their_pieces : ((mode == GEN_QUIETS) ? empty : ~our_pieces);

        // --- PAWNS ---
        Bitboard pawns = board.pieces[us][PAWN];
        while (pawns) {
            int from_sq = Bitboards::pop_lsb(pawns);
            Square from = static_cast<Square>(from_sq);

            int push_offset = (us == WHITE) ? 8 : -8;
            int double_push_offset = (us == WHITE) ? 16 : -16;
            int start_rank = (us == WHITE) ? 1 : 6;
            int promo_from_rank = (us == WHITE) ? 6 : 1;

            int single_idx = from_sq + push_offset;
            if (single_idx >= 0 && single_idx < 64) {
                Square single_push_sq = static_cast<Square>(single_idx);
                if (Bitboards::get_bit(empty, single_push_sq)) {
                    bool is_promo_push = (Types::rank_of(from) == promo_from_rank);
                    if ((is_promo_push && gen_caps) || (!is_promo_push && gen_quiets)) {
                        add_pawn_moves(moves, from, single_push_sq, QUIET_MOVE);
                    }
                    if (gen_quiets && Types::rank_of(from) == start_rank) {
                        int double_idx = from_sq + double_push_offset;
                        if (double_idx >= 0 && double_idx < 64) {
                            Square double_push_sq = static_cast<Square>(double_idx);
                            if (Bitboards::get_bit(empty, double_push_sq)) {
                                moves.push_back(Move(from, double_push_sq, DOUBLE_PAWN_PUSH));
                            }
                        }
                    }
                }
            }

            if (gen_caps) {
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
        }

        // --- KNIGHTS ---
        Bitboard knights = board.pieces[us][KNIGHT];
        while (knights) {
            int from_sq = Bitboards::pop_lsb(knights);
            Square from = static_cast<Square>(from_sq);
            Bitboard attacks = knight_attacks[from_sq] & targets;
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
            Bitboard attacks = get_bishop_attacks(from, occupied) & targets;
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
            Bitboard attacks = get_rook_attacks(from, occupied) & targets;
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
            Bitboard attacks = get_queen_attacks(from, occupied) & targets;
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
            Bitboard attacks = king_attacks[from_sq] & targets;
            while (attacks) {
                int to_sq = Bitboards::pop_lsb(attacks);
                Square to = static_cast<Square>(to_sq);
                uint16_t flags = Bitboards::get_bit(their_pieces, to) ? CAPTURE : QUIET_MOVE;
                moves.push_back(Move(from, to, flags));
            }

            if (gen_quiets) {
                if (us == WHITE) {
                    if ((board.castling_rights & 1) &&
                        Bitboards::get_bit(board.pieces[WHITE][ROOK], H1) &&
                        !Bitboards::get_bit(occupied, F1) && !Bitboards::get_bit(occupied, G1)) {
                        moves.push_back(Move(E1, G1, KING_CASTLE));
                    }
                    if ((board.castling_rights & 2) &&
                        Bitboards::get_bit(board.pieces[WHITE][ROOK], A1) &&
                        !Bitboards::get_bit(occupied, D1) && !Bitboards::get_bit(occupied, C1) && !Bitboards::get_bit(occupied, B1)) {
                        moves.push_back(Move(E1, C1, QUEEN_CASTLE));
                    }
                } else {
                    if ((board.castling_rights & 4) &&
                        Bitboards::get_bit(board.pieces[BLACK][ROOK], H8) &&
                        !Bitboards::get_bit(occupied, F8) && !Bitboards::get_bit(occupied, G8)) {
                        moves.push_back(Move(E8, G8, KING_CASTLE));
                    }
                    if ((board.castling_rights & 8) &&
                        Bitboards::get_bit(board.pieces[BLACK][ROOK], A8) &&
                        !Bitboards::get_bit(occupied, D8) && !Bitboards::get_bit(occupied, C8) && !Bitboards::get_bit(occupied, B8)) {
                        moves.push_back(Move(E8, C8, QUEEN_CASTLE));
                    }
                }
            }
        }
    }

    bool is_square_attacked(const Board& board, Square sq, Color by_color) {
        if (!Types::is_valid_square(sq)) return false;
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
        
        MoveList moves;
        generate_moves(board, moves, false);
        uint64_t nodes = 0;
        
        for (const Move& m : moves) {
            UndoState undo;
            if (board.make_move(m, undo)) {
                nodes += perft(board, depth - 1);
                board.unmake_move(m, undo);
            }
        }
        return nodes;
    }

    static inline Bitboard attackers_to_sq(const Board& board, Square sq, Bitboard occupied, Color side) {
        Color opp = (side == WHITE) ? BLACK : WHITE;
        Bitboard atk = 0;
        atk |= pawn_attacks[opp][sq] & board.pieces[side][PAWN];
        atk |= knight_attacks[sq] & board.pieces[side][KNIGHT];
        atk |= king_attacks[sq] & board.pieces[side][KING];
        Bitboard bq = board.pieces[side][BISHOP] | board.pieces[side][QUEEN];
        if (bq) atk |= get_bishop_attacks(sq, occupied) & bq;
        Bitboard rq = board.pieces[side][ROOK] | board.pieces[side][QUEEN];
        if (rq) atk |= get_rook_attacks(sq, occupied) & rq;
        return atk;
    }

    static inline PieceType piece_type_on(const Board& board, Color side, Square sq) {
        return board.piece_at(side, sq);
    }

    bool see_capture(const Board& board, const Move& move, int threshold) {
        if (move.flags() == KING_CASTLE || move.flags() == QUEEN_CASTLE) return 0 >= threshold;

        Square from = move.from();
        Square to = move.to();
        Color us = board.side_to_move;
        Color them = (us == WHITE) ? BLACK : WHITE;

        PieceType attacker = piece_type_on(board, us, from);
        if (attacker == NO_PIECE_TYPE) return false;

        int victim_val = 0;
        Bitboard occupied = board.all_pieces;
        if (move.flags() == EP_CAPTURE) {
            victim_val = Eval::piece_values[PAWN];
            Square cap_sq = static_cast<Square>(Types::rank_of(from) * 8 + Types::file_of(to));
            occupied &= ~(1ULL << cap_sq);
        } else if (move.is_capture()) {
            PieceType victim = piece_type_on(board, them, to);
            if (victim == NO_PIECE_TYPE) return false;
            victim_val = Eval::piece_values[victim];
        }

        PieceType piece_on_sq = attacker;
        int promo_gain = 0;
        if (move.is_promotion()) {
            static const PieceType promo_types[4] = { KNIGHT, BISHOP, ROOK, QUEEN };
            PieceType promo_piece = promo_types[move.flags() & 3];
            promo_gain = Eval::piece_values[promo_piece] - Eval::piece_values[PAWN];
            piece_on_sq = promo_piece;
        }

        int gain[32];
        int d = 0;
        gain[0] = victim_val + promo_gain - threshold;
        if (gain[0] < 0) return false;
        int balance = gain[0] - Eval::piece_values[piece_on_sq];
        if (balance >= 0) return true;
        occupied &= ~(1ULL << from);

        Color side = them;
        while (d + 1 < 32) {
            Bitboard side_attackers = attackers_to_sq(board, to, occupied, side) & occupied;
            if (!side_attackers) break;

            // Pick least valuable attacker for `side`.
            PieceType lva = NO_PIECE_TYPE;
            Bitboard lva_bb = 0;
            for (int p = PAWN; p <= KING; ++p) {
                Bitboard candidates = side_attackers & board.pieces[side][p];
                if (candidates) {
                    lva = static_cast<PieceType>(p);
                    lva_bb = candidates & (~candidates + 1); // isolate lowest bit
                    break;
                }
            }
            if (lva == NO_PIECE_TYPE) break;

            Color opp = (side == WHITE) ? BLACK : WHITE;
            // Cannot legally capture with the king if the opponent still attacks `to`.
            if (lva == KING) {
                Bitboard occ_without_king = occupied & ~lva_bb;
                if (attackers_to_sq(board, to, occ_without_king, opp) & occ_without_king) {
                    break;
                }
            }

            ++d;
            gain[d] = Eval::piece_values[piece_on_sq] - gain[d - 1];
            piece_on_sq = lva;
            occupied &= ~lva_bb;
            side = opp;
        }

        while (d > 0) {
            gain[d - 1] = -std::max(-gain[d - 1], gain[d]);
            --d;
        }
        return gain[0] >= 0;
    }
}
