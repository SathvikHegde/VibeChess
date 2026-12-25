#include "board.h"
#include "evaluate.h"
#include "move.h"
#include "movegen.h"
#include "tt.h"
#include <algorithm>
#include <cctype>
#include <charconv>
#include <iostream>
#include <sstream>

const std::string Board::START_FEN = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";

namespace {
    bool parse_non_negative_int(const std::string& token, int& out) {
        if (token.empty()) return false;
        int val = 0;
        const char* begin = token.data();
        const char* end = begin + token.size();
        auto [ptr, ec] = std::from_chars(begin, end, val);
        if (ec != std::errc() || ptr != end || val < 0) return false;
        out = val;
        return true;
    }

    static inline int psqt_delta_mg(Color c, PieceType p, Square sq) {
        int pst_sq = (c == WHITE) ? (sq ^ 56) : sq;
        int v = Eval::mg_val[p] + Eval::mg_pst[p][pst_sq];
        return (c == WHITE) ? v : -v;
    }

    static inline int psqt_delta_eg(Color c, PieceType p, Square sq) {
        int pst_sq = (c == WHITE) ? (sq ^ 56) : sq;
        int v = Eval::eg_val[p] + Eval::eg_pst[p][pst_sq];
        return (c == WHITE) ? v : -v;
    }
}

void Bitboards::print(Bitboard bb) {
    std::cout << "\n";
    for (int rank = 7; rank >= 0; --rank) {
        for (int file = 0; file < 8; ++file) {
            Square sq = static_cast<Square>(rank * 8 + file);
            if (file == 0) std::cout << rank + 1 << "  ";
            std::cout << (get_bit(bb, sq) ? "1 " : ". ");
        }
        std::cout << "\n";
    }
    std::cout << "\n   a b c d e f g h\n";
    std::cout << "Bitboard: " << bb << "\n\n";
}

void Board::update_composite_bitboards() {
    colors[WHITE] = pieces[WHITE][PAWN] | pieces[WHITE][KNIGHT] | pieces[WHITE][BISHOP] |
                    pieces[WHITE][ROOK] | pieces[WHITE][QUEEN] | pieces[WHITE][KING];
    colors[BLACK] = pieces[BLACK][PAWN] | pieces[BLACK][KNIGHT] | pieces[BLACK][BISHOP] |
                    pieces[BLACK][ROOK] | pieces[BLACK][QUEEN] | pieces[BLACK][KING];
    all_pieces = colors[WHITE] | colors[BLACK];
}

void Board::recompute_incremental() {
    std::fill(std::begin(mailbox), std::end(mailbox), EMPTY_SQ);
    psqt_mg = 0;
    psqt_eg = 0;
    phase = 0;
    minor_hash = 0;
    for (int c = 0; c < 2; ++c) {
        Color us = static_cast<Color>(c);
        for (int p = 0; p < 6; ++p) {
            Bitboard b = pieces[us][p];
            while (b) {
                Square sq = static_cast<Square>(Bitboards::pop_lsb(b));
                mailbox[sq] = static_cast<uint8_t>(c * 6 + p);
                psqt_mg += psqt_delta_mg(us, static_cast<PieceType>(p), sq);
                psqt_eg += psqt_delta_eg(us, static_cast<PieceType>(p), sq);
                phase += Eval::phase_weights[p];
                if (p == KNIGHT || p == BISHOP || p == KING) {
                    minor_hash ^= TT::piece_keys[us][p][sq];
                }
            }
        }
    }
    hash = TT::generate_hash(*this);
    pawn_hash = TT::generate_pawn_hash(*this);
}

bool Board::load_fen(const std::string& fen) {
    Board tmp;
    std::istringstream stream(fen);
    std::string token;

    if (!(stream >> token)) return false;
    int rank = 7;
    int file = 0;
    for (char raw_c : token) {
        unsigned char uc = static_cast<unsigned char>(raw_c);
        if (raw_c == '/') {
            if (file != 8 || rank <= 0) return false;
            --rank;
            file = 0;
        } else if (std::isdigit(uc)) {
            int skip = raw_c - '0';
            if (skip < 1 || skip > 8 || file + skip > 8) return false;
            file += skip;
        } else {
            if (file >= 8 || rank < 0) return false;
            Color color = std::isupper(uc) ? WHITE : BLACK;
            PieceType type = NO_PIECE_TYPE;
            switch (std::tolower(uc)) {
                case 'p': type = PAWN; break;
                case 'n': type = KNIGHT; break;
                case 'b': type = BISHOP; break;
                case 'r': type = ROOK; break;
                case 'q': type = QUEEN; break;
                case 'k': type = KING; break;
                default: return false;
            }
            int sq = rank * 8 + file;
            if (sq < 0 || sq >= 64) return false;
            Bitboards::set_bit(tmp.pieces[color][type], static_cast<Square>(sq));
            ++file;
        }
    }
    if (rank != 0 || file != 8) return false;
    if (Bitboards::count_bits(tmp.pieces[WHITE][KING]) != 1 ||
        Bitboards::count_bits(tmp.pieces[BLACK][KING]) != 1) {
        return false;
    }
    tmp.update_composite_bitboards();

    if (!(stream >> token)) return false;
    if (token == "w") tmp.side_to_move = WHITE;
    else if (token == "b") tmp.side_to_move = BLACK;
    else return false;

    if (stream >> token) {
        if (token != "-") {
            for (char c : token) {
                if (c == 'K') tmp.castling_rights |= 1;
                else if (c == 'Q') tmp.castling_rights |= 2;
                else if (c == 'k') tmp.castling_rights |= 4;
                else if (c == 'q') tmp.castling_rights |= 8;
                else return false;
            }
        }
        if (!Bitboards::get_bit(tmp.pieces[WHITE][KING], E1)) tmp.castling_rights &= ~3;
        if (!Bitboards::get_bit(tmp.pieces[WHITE][ROOK], H1)) tmp.castling_rights &= ~1;
        if (!Bitboards::get_bit(tmp.pieces[WHITE][ROOK], A1)) tmp.castling_rights &= ~2;
        if (!Bitboards::get_bit(tmp.pieces[BLACK][KING], E8)) tmp.castling_rights &= ~12;
        if (!Bitboards::get_bit(tmp.pieces[BLACK][ROOK], H8)) tmp.castling_rights &= ~4;
        if (!Bitboards::get_bit(tmp.pieces[BLACK][ROOK], A8)) tmp.castling_rights &= ~8;
    }

    if (stream >> token) {
        if (token != "-") {
            if (token.size() != 2 || token[0] < 'a' || token[0] > 'h' ||
                (token[1] != '3' && token[1] != '6')) {
                return false;
            }
            tmp.en_passant = static_cast<Square>((token[1] - '1') * 8 + (token[0] - 'a'));
        }
    }

    if (stream >> token) {
        int hm = 0;
        if (!parse_non_negative_int(token, hm)) return false;
        tmp.half_move_clock = hm;
    }

    if (stream >> token) {
        int fm = 1;
        if (!parse_non_negative_int(token, fm) || fm < 1) return false;
        tmp.full_move_number = fm;
    }

    tmp.recompute_incremental();
    *this = tmp;
    return true;
}

void Board::print() const {
    static const char chars[13] = { 'P','N','B','R','Q','K','p','n','b','r','q','k','.' };
    std::cout << "\n";
    for (int rank = 7; rank >= 0; --rank) {
        for (int file = 0; file < 8; ++file) {
            if (file == 0) std::cout << rank + 1 << "  ";
            std::cout << chars[mailbox[rank * 8 + file]] << " ";
        }
        std::cout << "\n";
    }
    std::cout << "\n   a b c d e f g h\n\n";
    std::cout << "Side to move    : " << (side_to_move == WHITE ? "White" : "Black") << "\n";
    std::string castling;
    if (castling_rights & 1) castling += "K";
    if (castling_rights & 2) castling += "Q";
    if (castling_rights & 4) castling += "k";
    if (castling_rights & 8) castling += "q";
    std::cout << "Castling rights : " << (castling.empty() ? "-" : castling) << "\n";
    std::cout << "En passant      : " << Types::square_to_string(en_passant) << "\n";
    std::cout << "Halfmove clock  : " << half_move_clock << "\n";
    std::cout << "Fullmove number : " << full_move_number << "\n\n";
}

Square Board::get_king_square(Color c) const {
    if (pieces[c][KING] == 0) return NO_SQUARE;
    return static_cast<Square>(Bitboards::lsb(pieces[c][KING]));
}

bool Board::is_insufficient_material() const {
    if (pieces[WHITE][PAWN] || pieces[BLACK][PAWN] ||
        pieces[WHITE][ROOK] || pieces[BLACK][ROOK] ||
        pieces[WHITE][QUEEN] || pieces[BLACK][QUEEN]) {
        return false;
    }
    int wn = Bitboards::count_bits(pieces[WHITE][KNIGHT]);
    int bn = Bitboards::count_bits(pieces[BLACK][KNIGHT]);
    int wb = Bitboards::count_bits(pieces[WHITE][BISHOP]);
    int bb = Bitboards::count_bits(pieces[BLACK][BISHOP]);
    int total_minors = wn + bn + wb + bb;
    if (total_minors <= 1) return true;
    if (total_minors == 2 && wn == 0 && bn == 0 && wb == 1 && bb == 1) {
        int wsq = Bitboards::lsb(pieces[WHITE][BISHOP]);
        int bsq = Bitboards::lsb(pieces[BLACK][BISHOP]);
        return ((wsq >> 3) + (wsq & 7)) % 2 == ((bsq >> 3) + (bsq & 7)) % 2;
    }
    return false;
}

bool Board::is_pseudo_legal(const Move& m) const {
    if (m.is_null()) return false;
    Square from = m.from();
    Square to = m.to();
    if (!Types::is_valid_square(from) || !Types::is_valid_square(to) || from == to) return false;

    Color us = side_to_move;
    Color them = (us == WHITE) ? BLACK : WHITE;
    uint8_t pc = mailbox[from];
    if (pc == EMPTY_SQ || (pc / 6) != static_cast<int>(us)) return false;

    PieceType pt = static_cast<PieceType>(pc % 6);
    uint16_t flags = m.flags();
    uint8_t dest_pc = mailbox[to];
    bool dest_enemy = (dest_pc != EMPTY_SQ && (dest_pc / 6) == static_cast<int>(them));
    bool dest_empty = (dest_pc == EMPTY_SQ);

    if (dest_pc != EMPTY_SQ && (dest_pc / 6) == static_cast<int>(us)) return false;

    if (flags == KING_CASTLE) {
        if (pt != KING) return false;
        if (us == WHITE) return from == E1 && to == G1 && (castling_rights & 1) && mailbox[H1] == ROOK && mailbox[F1] == EMPTY_SQ && mailbox[G1] == EMPTY_SQ;
        return from == E8 && to == G8 && (castling_rights & 4) && mailbox[H8] == 6 + ROOK && mailbox[F8] == EMPTY_SQ && mailbox[G8] == EMPTY_SQ;
    }
    if (flags == QUEEN_CASTLE) {
        if (pt != KING) return false;
        if (us == WHITE) return from == E1 && to == C1 && (castling_rights & 2) && mailbox[A1] == ROOK && mailbox[D1] == EMPTY_SQ && mailbox[C1] == EMPTY_SQ && mailbox[B1] == EMPTY_SQ;
        return from == E8 && to == C8 && (castling_rights & 8) && mailbox[A8] == 6 + ROOK && mailbox[D8] == EMPTY_SQ && mailbox[C8] == EMPTY_SQ && mailbox[B8] == EMPTY_SQ;
    }

    if (pt == PAWN) {
        int dir = (us == WHITE) ? 8 : -8;
        int start_r = (us == WHITE) ? 1 : 6;
        int promo_r = (us == WHITE) ? 7 : 0;
        int to_r = to >> 3;
        bool is_promo_sq = (to_r == promo_r);
        if (m.is_promotion() != is_promo_sq) return false;

        if (flags == EP_CAPTURE) {
            return en_passant == to && dest_empty &&
                   (MoveGen::pawn_attacks[us][from] & (1ULL << to));
        }
        if (flags == DOUBLE_PAWN_PUSH) {
            return (from >> 3) == start_r && (from + 2 * dir == to) &&
                   mailbox[from + dir] == EMPTY_SQ && dest_empty;
        }
        if (m.is_capture()) {
            return dest_enemy && (MoveGen::pawn_attacks[us][from] & (1ULL << to));
        }
        return (from + dir == to) && dest_empty;
    }

    if (m.is_promotion() || flags == DOUBLE_PAWN_PUSH || flags == EP_CAPTURE) return false;
    if (m.is_capture() != dest_enemy) return false;

    Bitboard to_bb = 1ULL << to;
    switch (pt) {
        case KNIGHT: return (MoveGen::knight_attacks[from] & to_bb) != 0;
        case BISHOP: return (MoveGen::get_bishop_attacks(from, all_pieces) & to_bb) != 0;
        case ROOK:   return (MoveGen::get_rook_attacks(from, all_pieces) & to_bb) != 0;
        case QUEEN:  return (MoveGen::get_queen_attacks(from, all_pieces) & to_bb) != 0;
        case KING:   return (MoveGen::king_attacks[from] & to_bb) != 0;
        default:     return false;
    }
}

bool Board::make_move(const Move& m, UndoState& undo) {
    if (m.is_null()) return false;
    Square from = m.from();
    Square to = m.to();
    if (!Types::is_valid_square(from) || !Types::is_valid_square(to) || from == to) return false;

    Color us = side_to_move;
    Color them = (us == WHITE) ? BLACK : WHITE;
    uint8_t moved = mailbox[from];
    if (moved == EMPTY_SQ || (moved / 6) != static_cast<int>(us)) return false;

    uint16_t flags = m.flags();
    if (flags == KING_CASTLE) {
        Square rook_sq = (us == WHITE) ? H1 : H8;
        if (!Bitboards::get_bit(pieces[us][ROOK], rook_sq)) return false;
    } else if (flags == QUEEN_CASTLE) {
        Square rook_sq = (us == WHITE) ? A1 : A8;
        if (!Bitboards::get_bit(pieces[us][ROOK], rook_sq)) return false;
    }

    undo.hash = hash;
    undo.pawn_hash = pawn_hash;
    undo.minor_hash = minor_hash;
    undo.psqt_mg = psqt_mg;
    undo.psqt_eg = psqt_eg;
    undo.phase = phase;
    undo.castling_rights = castling_rights;
    undo.en_passant = en_passant;
    undo.half_move_clock = half_move_clock;
    undo.full_move_number = full_move_number;
    undo.moved_piece = moved;
    undo.captured_piece = EMPTY_SQ;

    PieceType ptr = static_cast<PieceType>(moved % 6);

    if (en_passant != NO_SQUARE) hash ^= TT::ep_keys[en_passant];
    hash ^= TT::castling_keys[castling_rights];

    // Remove moving piece
    Bitboards::clear_bit(pieces[us][ptr], from);
    Bitboards::clear_bit(colors[us], from);
    mailbox[from] = EMPTY_SQ;
    hash ^= TT::piece_keys[us][ptr][from];
    psqt_mg -= psqt_delta_mg(us, ptr, from);
    psqt_eg -= psqt_delta_eg(us, ptr, from);
    if (ptr == PAWN) pawn_hash ^= TT::piece_keys[us][PAWN][from];
    else if (ptr == KNIGHT || ptr == BISHOP || ptr == KING) minor_hash ^= TT::piece_keys[us][ptr][from];

    // Handle capture
    if (m.is_capture()) {
        if (flags == EP_CAPTURE) {
            Square cap_sq = static_cast<Square>(Types::rank_of(from) * 8 + Types::file_of(to));
            undo.captured_piece = static_cast<uint8_t>(them * 6 + PAWN);
            Bitboards::clear_bit(pieces[them][PAWN], cap_sq);
            Bitboards::clear_bit(colors[them], cap_sq);
            mailbox[cap_sq] = EMPTY_SQ;
            hash ^= TT::piece_keys[them][PAWN][cap_sq];
            pawn_hash ^= TT::piece_keys[them][PAWN][cap_sq];
            psqt_mg -= psqt_delta_mg(them, PAWN, cap_sq);
            psqt_eg -= psqt_delta_eg(them, PAWN, cap_sq);
        } else {
            uint8_t cap = mailbox[to];
            if (cap != EMPTY_SQ) {
                PieceType cap_pt = static_cast<PieceType>(cap % 6);
                undo.captured_piece = cap;
                Bitboards::clear_bit(pieces[them][cap_pt], to);
                Bitboards::clear_bit(colors[them], to);
                hash ^= TT::piece_keys[them][cap_pt][to];
                psqt_mg -= psqt_delta_mg(them, cap_pt, to);
                psqt_eg -= psqt_delta_eg(them, cap_pt, to);
                phase -= Eval::phase_weights[cap_pt];
                if (cap_pt == PAWN) pawn_hash ^= TT::piece_keys[them][PAWN][to];
                else if (cap_pt == KNIGHT || cap_pt == BISHOP || cap_pt == KING) minor_hash ^= TT::piece_keys[them][cap_pt][to];
            }
        }
    }

    // Place moving (or promoted) piece
    PieceType place_type = ptr;
    if (m.is_promotion()) {
        static const PieceType promo_types[4] = { KNIGHT, BISHOP, ROOK, QUEEN };
        place_type = promo_types[flags & 3];
        phase += Eval::phase_weights[place_type];
    }
    Bitboards::set_bit(pieces[us][place_type], to);
    Bitboards::set_bit(colors[us], to);
    mailbox[to] = static_cast<uint8_t>(us * 6 + place_type);
    hash ^= TT::piece_keys[us][place_type][to];
    psqt_mg += psqt_delta_mg(us, place_type, to);
    psqt_eg += psqt_delta_eg(us, place_type, to);
    if (place_type == PAWN) pawn_hash ^= TT::piece_keys[us][PAWN][to];
    else if (place_type == KNIGHT || place_type == BISHOP || place_type == KING) minor_hash ^= TT::piece_keys[us][place_type][to];

    // Castling rook move
    if (flags == KING_CASTLE) {
        Square r_from = (us == WHITE) ? H1 : H8;
        Square r_to   = (us == WHITE) ? F1 : F8;
        Bitboards::clear_bit(pieces[us][ROOK], r_from);
        Bitboards::clear_bit(colors[us], r_from);
        Bitboards::set_bit(pieces[us][ROOK], r_to);
        Bitboards::set_bit(colors[us], r_to);
        mailbox[r_from] = EMPTY_SQ;
        mailbox[r_to] = static_cast<uint8_t>(us * 6 + ROOK);
        hash ^= TT::piece_keys[us][ROOK][r_from] ^ TT::piece_keys[us][ROOK][r_to];
        psqt_mg += psqt_delta_mg(us, ROOK, r_to) - psqt_delta_mg(us, ROOK, r_from);
        psqt_eg += psqt_delta_eg(us, ROOK, r_to) - psqt_delta_eg(us, ROOK, r_from);
    } else if (flags == QUEEN_CASTLE) {
        Square r_from = (us == WHITE) ? A1 : A8;
        Square r_to   = (us == WHITE) ? D1 : D8;
        Bitboards::clear_bit(pieces[us][ROOK], r_from);
        Bitboards::clear_bit(colors[us], r_from);
        Bitboards::set_bit(pieces[us][ROOK], r_to);
        Bitboards::set_bit(colors[us], r_to);
        mailbox[r_from] = EMPTY_SQ;
        mailbox[r_to] = static_cast<uint8_t>(us * 6 + ROOK);
        hash ^= TT::piece_keys[us][ROOK][r_from] ^ TT::piece_keys[us][ROOK][r_to];
        psqt_mg += psqt_delta_mg(us, ROOK, r_to) - psqt_delta_mg(us, ROOK, r_from);
        psqt_eg += psqt_delta_eg(us, ROOK, r_to) - psqt_delta_eg(us, ROOK, r_from);
    }

    all_pieces = colors[WHITE] | colors[BLACK];

    en_passant = NO_SQUARE;
    if (flags == DOUBLE_PAWN_PUSH) {
        en_passant = static_cast<Square>((from + to) / 2);
        hash ^= TT::ep_keys[en_passant];
    }

    if (ptr == KING) castling_rights &= (us == WHITE) ? 12 : 3;
    if (from == A1 || to == A1) castling_rights &= ~2;
    if (from == H1 || to == H1) castling_rights &= ~1;
    if (from == A8 || to == A8) castling_rights &= ~8;
    if (from == H8 || to == H8) castling_rights &= ~4;
    hash ^= TT::castling_keys[castling_rights];

    side_to_move = them;
    hash ^= TT::side_key;
    if (us == BLACK) full_move_number++;
    if (ptr == PAWN || m.is_capture()) half_move_clock = 0;
    else half_move_clock++;

    // Legality check
    Square king_sq = get_king_square(us);
    if (king_sq == NO_SQUARE || MoveGen::is_square_attacked(*this, king_sq, them)) {
        unmake_move(m, undo);
        return false;
    }
    if (flags == KING_CASTLE || flags == QUEEN_CASTLE) {
        Square pass_sq = (flags == KING_CASTLE) ? static_cast<Square>(from + 1) : static_cast<Square>(from - 1);
        if (MoveGen::is_square_attacked(*this, from, them) || MoveGen::is_square_attacked(*this, pass_sq, them)) {
            unmake_move(m, undo);
            return false;
        }
    }
    return true;
}

void Board::unmake_move(const Move& m, const UndoState& undo) {
    Square from = m.from();
    Square to = m.to();
    uint16_t flags = m.flags();
    Color us = (side_to_move == WHITE) ? BLACK : WHITE;
    Color them = side_to_move;
    side_to_move = us;

    uint8_t moved = undo.moved_piece;
    PieceType ptr = static_cast<PieceType>(moved % 6);
    uint8_t placed = mailbox[to];
    PieceType place_type = static_cast<PieceType>(placed % 6);

    // Undo castling rook
    if (flags == KING_CASTLE) {
        Square r_from = (us == WHITE) ? H1 : H8;
        Square r_to   = (us == WHITE) ? F1 : F8;
        Bitboards::clear_bit(pieces[us][ROOK], r_to);
        Bitboards::clear_bit(colors[us], r_to);
        Bitboards::set_bit(pieces[us][ROOK], r_from);
        Bitboards::set_bit(colors[us], r_from);
        mailbox[r_to] = EMPTY_SQ;
        mailbox[r_from] = static_cast<uint8_t>(us * 6 + ROOK);
    } else if (flags == QUEEN_CASTLE) {
        Square r_from = (us == WHITE) ? A1 : A8;
        Square r_to   = (us == WHITE) ? D1 : D8;
        Bitboards::clear_bit(pieces[us][ROOK], r_to);
        Bitboards::clear_bit(colors[us], r_to);
        Bitboards::set_bit(pieces[us][ROOK], r_from);
        Bitboards::set_bit(colors[us], r_from);
        mailbox[r_to] = EMPTY_SQ;
        mailbox[r_from] = static_cast<uint8_t>(us * 6 + ROOK);
    }

    // Remove placed piece from `to` and restore moving piece on `from`
    Bitboards::clear_bit(pieces[us][place_type], to);
    Bitboards::clear_bit(colors[us], to);
    mailbox[to] = EMPTY_SQ;

    Bitboards::set_bit(pieces[us][ptr], from);
    Bitboards::set_bit(colors[us], from);
    mailbox[from] = moved;

    // Restore captured piece
    if (undo.captured_piece != EMPTY_SQ) {
        PieceType cap_pt = static_cast<PieceType>(undo.captured_piece % 6);
        Square cap_sq = (flags == EP_CAPTURE)
            ? static_cast<Square>(Types::rank_of(from) * 8 + Types::file_of(to))
            : to;
        Bitboards::set_bit(pieces[them][cap_pt], cap_sq);
        Bitboards::set_bit(colors[them], cap_sq);
        mailbox[cap_sq] = undo.captured_piece;
    }

    all_pieces = colors[WHITE] | colors[BLACK];

    hash = undo.hash;
    pawn_hash = undo.pawn_hash;
    minor_hash = undo.minor_hash;
    psqt_mg = undo.psqt_mg;
    psqt_eg = undo.psqt_eg;
    phase = undo.phase;
    castling_rights = undo.castling_rights;
    en_passant = undo.en_passant;
    half_move_clock = undo.half_move_clock;
    full_move_number = undo.full_move_number;
}

bool Board::make_move(const Move& m) {
    UndoState undo;
    return make_move(m, undo);
}

void Board::make_null_move(UndoState& undo) {
    undo.hash = hash;
    undo.en_passant = en_passant;
    undo.full_move_number = full_move_number;
    if (en_passant != NO_SQUARE) {
        hash ^= TT::ep_keys[en_passant];
        en_passant = NO_SQUARE;
    }
    side_to_move = (side_to_move == WHITE) ? BLACK : WHITE;
    hash ^= TT::side_key;
    if (side_to_move == WHITE) full_move_number++;
}

void Board::unmake_null_move(const UndoState& undo) {
    side_to_move = (side_to_move == WHITE) ? BLACK : WHITE;
    hash = undo.hash;
    en_passant = undo.en_passant;
    full_move_number = undo.full_move_number;
}

void Board::make_null_move() {
    UndoState undo;
    make_null_move(undo);
}
