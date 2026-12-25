#include "board.h"
#include "move.h"
#include "movegen.h"
#include "tt.h"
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
}

void Bitboards::print(Bitboard bb) {
    std::cout << "\n";
    for (int rank = 7; rank >= 0; --rank) {
        for (int file = 0; file < 8; ++file) {
            Square sq = static_cast<Square>(rank * 8 + file);
            if (file == 0) std::cout << rank + 1 << "  "; // Print rank number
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

bool Board::load_fen(const std::string& fen) {
    Board tmp;
    std::istringstream stream(fen);
    std::string token;

    // 1. Piece placement (required)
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

    // 2. Side to move (required)
    if (!(stream >> token)) return false;
    if (token == "w") tmp.side_to_move = WHITE;
    else if (token == "b") tmp.side_to_move = BLACK;
    else return false;

    // 3. Castling rights (optional; defaults to none)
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
        // Strip impossible castling rights if king or rook isn't on its home square.
        if (!Bitboards::get_bit(tmp.pieces[WHITE][KING], E1)) tmp.castling_rights &= ~3;
        if (!Bitboards::get_bit(tmp.pieces[WHITE][ROOK], H1)) tmp.castling_rights &= ~1;
        if (!Bitboards::get_bit(tmp.pieces[WHITE][ROOK], A1)) tmp.castling_rights &= ~2;
        if (!Bitboards::get_bit(tmp.pieces[BLACK][KING], E8)) tmp.castling_rights &= ~12;
        if (!Bitboards::get_bit(tmp.pieces[BLACK][ROOK], H8)) tmp.castling_rights &= ~4;
        if (!Bitboards::get_bit(tmp.pieces[BLACK][ROOK], A8)) tmp.castling_rights &= ~8;
    }

    // 4. En passant square (optional; defaults to NO_SQUARE)
    if (stream >> token) {
        if (token != "-") {
            if (token.size() != 2 || token[0] < 'a' || token[0] > 'h' ||
                (token[1] != '3' && token[1] != '6')) {
                return false;
            }
            int ep_file = token[0] - 'a';
            int ep_rank = token[1] - '1';
            tmp.en_passant = static_cast<Square>(ep_rank * 8 + ep_file);
        }
    }

    // 5. Halfmove clock (optional)
    if (stream >> token) {
        int hm = 0;
        if (!parse_non_negative_int(token, hm)) return false;
        tmp.half_move_clock = hm;
    }

    // 6. Fullmove number (optional)
    if (stream >> token) {
        int fm = 1;
        if (!parse_non_negative_int(token, fm) || fm < 1) return false;
        tmp.full_move_number = fm;
    }

    tmp.hash = TT::generate_hash(tmp);
    *this = tmp;
    return true;
}

void Board::print() const {
    const char piece_chars[2][6] = {
        {'P', 'N', 'B', 'R', 'Q', 'K'}, // White pieces
        {'p', 'n', 'b', 'r', 'q', 'k'}  // Black pieces
    };

    std::cout << "\n";
    for (int rank = 7; rank >= 0; --rank) {
        for (int file = 0; file < 8; ++file) {
            Square sq = static_cast<Square>(rank * 8 + file);
            if (file == 0) std::cout << rank + 1 << "  ";

            char c = '.';
            for (int color = 0; color < 2; ++color) {
                for (int piece = 0; piece < 6; ++piece) {
                    if (Bitboards::get_bit(pieces[color][piece], sq)) {
                        c = piece_chars[color][piece];
                        break;
                    }
                }
            }
            std::cout << c << " ";
        }
        std::cout << "\n";
    }
    std::cout << "\n   a b c d e f g h\n\n";

    std::cout << "Side to move    : " << (side_to_move == WHITE ? "White" : "Black") << "\n";
    
    std::string castling = "";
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

    if (total_minors <= 1) return true; // K vs K, K+N vs K, K+B vs K
    if (total_minors == 2 && wn == 0 && bn == 0 && wb == 1 && bb == 1) {
        // K+B vs K+B with bishops on same square color
        int wsq = Bitboards::lsb(pieces[WHITE][BISHOP]);
        int bsq = Bitboards::lsb(pieces[BLACK][BISHOP]);
        int wcol = (Types::rank_of(static_cast<Square>(wsq)) + Types::file_of(static_cast<Square>(wsq))) & 1;
        int bcol = (Types::rank_of(static_cast<Square>(bsq)) + Types::file_of(static_cast<Square>(bsq))) & 1;
        return wcol == bcol;
    }
    return false;
}

bool Board::make_move(const Move& m) {
    if (m.is_null()) return false;
    Square from = m.from();
    Square to = m.to();
    if (!Types::is_valid_square(from) || !Types::is_valid_square(to) || from == to) return false;

    uint16_t flags = m.flags();
    Color us = side_to_move;
    Color them = (us == WHITE) ? BLACK : WHITE;

    PieceType ptr = NO_PIECE_TYPE;
    for (int p = 0; p < 6; ++p) {
        if (Bitboards::get_bit(pieces[us][p], from)) {
            ptr = static_cast<PieceType>(p);
            break;
        }
    }
    if (ptr == NO_PIECE_TYPE) return false;

    // Verify rook exists before permitting castling.
    if (flags == KING_CASTLE) {
        Square rook_sq = (us == WHITE) ? H1 : H8;
        if (!Bitboards::get_bit(pieces[us][ROOK], rook_sq)) return false;
    } else if (flags == QUEEN_CASTLE) {
        Square rook_sq = (us == WHITE) ? A1 : A8;
        if (!Bitboards::get_bit(pieces[us][ROOK], rook_sq)) return false;
    }

    // Incrementally update Zobrist hash.
    if (en_passant != NO_SQUARE) {
        hash ^= TT::ep_keys[en_passant];
    }
    hash ^= TT::castling_keys[castling_rights];

    // Remove moving piece from origin
    Bitboards::clear_bit(pieces[us][ptr], from);
    hash ^= TT::piece_keys[us][ptr][from];

    // Handle captures
    if (m.is_capture()) {
        if (flags == EP_CAPTURE) {
            Square cap_sq = static_cast<Square>(Types::rank_of(from) * 8 + Types::file_of(to));
            Bitboards::clear_bit(pieces[them][PAWN], cap_sq);
            hash ^= TT::piece_keys[them][PAWN][cap_sq];
        } else {
            for (int p = 0; p < 6; ++p) {
                if (Bitboards::get_bit(pieces[them][p], to)) {
                    Bitboards::clear_bit(pieces[them][p], to);
                    hash ^= TT::piece_keys[them][p][to];
                    break;
                }
            }
        }
    }

    PieceType place_type = ptr;
    if (m.is_promotion()) {
        int promo = flags & 3;
        if (promo == 0) place_type = KNIGHT;
        else if (promo == 1) place_type = BISHOP;
        else if (promo == 2) place_type = ROOK;
        else if (promo == 3) place_type = QUEEN;
    }
    Bitboards::set_bit(pieces[us][place_type], to);
    hash ^= TT::piece_keys[us][place_type][to];

    if (flags == KING_CASTLE) {
        if (us == WHITE) {
            Bitboards::clear_bit(pieces[WHITE][ROOK], H1);
            Bitboards::set_bit(pieces[WHITE][ROOK], F1);
            hash ^= TT::piece_keys[WHITE][ROOK][H1] ^ TT::piece_keys[WHITE][ROOK][F1];
        } else {
            Bitboards::clear_bit(pieces[BLACK][ROOK], H8);
            Bitboards::set_bit(pieces[BLACK][ROOK], F8);
            hash ^= TT::piece_keys[BLACK][ROOK][H8] ^ TT::piece_keys[BLACK][ROOK][F8];
        }
    } else if (flags == QUEEN_CASTLE) {
        if (us == WHITE) {
            Bitboards::clear_bit(pieces[WHITE][ROOK], A1);
            Bitboards::set_bit(pieces[WHITE][ROOK], D1);
            hash ^= TT::piece_keys[WHITE][ROOK][A1] ^ TT::piece_keys[WHITE][ROOK][D1];
        } else {
            Bitboards::clear_bit(pieces[BLACK][ROOK], A8);
            Bitboards::set_bit(pieces[BLACK][ROOK], D8);
            hash ^= TT::piece_keys[BLACK][ROOK][A8] ^ TT::piece_keys[BLACK][ROOK][D8];
        }
    }

    en_passant = NO_SQUARE;
    if (flags == DOUBLE_PAWN_PUSH) {
        en_passant = static_cast<Square>((from + to) / 2);
        hash ^= TT::ep_keys[en_passant];
    }

    if (ptr == KING) {
        castling_rights &= (us == WHITE) ? 12 : 3;
    }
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

    update_composite_bitboards();

    Square king_sq = get_king_square(us);
    if (king_sq == NO_SQUARE) return false;
    if (MoveGen::is_square_attacked(*this, king_sq, them)) return false;

    if (flags == KING_CASTLE || flags == QUEEN_CASTLE) {
        if (MoveGen::is_square_attacked(*this, from, them)) return false;
        Square passing_sq = (flags == KING_CASTLE) ? static_cast<Square>(from + 1) : static_cast<Square>(from - 1);
        if (MoveGen::is_square_attacked(*this, passing_sq, them)) return false;
    }

    return true;
}

void Board::make_null_move() {
    if (en_passant != NO_SQUARE) {
        hash ^= TT::ep_keys[en_passant];
        en_passant = NO_SQUARE;
    }
    side_to_move = (side_to_move == WHITE) ? BLACK : WHITE;
    hash ^= TT::side_key;
    if (side_to_move == WHITE) full_move_number++;
}
