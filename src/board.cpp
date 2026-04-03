#include "board.h"
#include "move.h"
#include "movegen.h"
#include <vector>
#include <sstream>

const std::string Board::START_FEN = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";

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

void Board::load_fen(const std::string& fen) {
    // Reset state
    for (int c = 0; c < 2; ++c) {
        for (int p = 0; p < 6; ++p) {
            pieces[c][p] = 0;
        }
    }
    castling_rights = 0;
    en_passant = NO_SQUARE;
    half_move_clock = 0;
    full_move_number = 1;

    std::istringstream stream(fen);
    std::string token;
    
    // 1. Piece placement
    stream >> token;
    int square = 56; // Start at A8 (rank 7, file 0)
    for (char c : token) {
        if (c == '/') {
            square -= 16; // Move to the start of the next rank down
        } else if (isdigit(c)) {
            square += (c - '0');
        } else {
            Color color = isupper(c) ? WHITE : BLACK;
            PieceType type = NO_PIECE_TYPE;
            switch (tolower(c)) {
                case 'p': type = PAWN; break;
                case 'n': type = KNIGHT; break;
                case 'b': type = BISHOP; break;
                case 'r': type = ROOK; break;
                case 'q': type = QUEEN; break;
                case 'k': type = KING; break;
            }
            if (type != NO_PIECE_TYPE) {
                Bitboards::set_bit(pieces[color][type], static_cast<Square>(square));
                square++;
            }
        }
    }
    update_composite_bitboards();

    // 2. Side to move
    stream >> token;
    side_to_move = (token == "w") ? WHITE : BLACK;

    // 3. Castling rights
    stream >> token;
    if (token != "-") {
        for (char c : token) {
            if (c == 'K') castling_rights |= 1;
            if (c == 'Q') castling_rights |= 2;
            if (c == 'k') castling_rights |= 4;
            if (c == 'q') castling_rights |= 8;
        }
    }

    // 4. En passant square
    stream >> token;
    if (token != "-") {
        int file = token[0] - 'a';
        int rank = token[1] - '1';
        en_passant = static_cast<Square>(rank * 8 + file);
    }

    // 5. Halfmove clock
    if (stream >> token) {
        half_move_clock = std::stoi(token);
    }

    // 6. Fullmove number
    if (stream >> token) {
        full_move_number = std::stoi(token);
    }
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
    return static_cast<Square>(Bitboards::lsb(pieces[c][KING]));
}

bool Board::make_move(const Move& m) {
    Square from = m.from();
    Square to = m.to();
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

    // Remove from origin
    Bitboards::clear_bit(pieces[us][ptr], from);

    // Handle captures
    if (m.is_capture()) {
        if (flags == EP_CAPTURE) {
            Square cap_sq = static_cast<Square>(Types::rank_of(from) * 8 + Types::file_of(to));
            Bitboards::clear_bit(pieces[them][PAWN], cap_sq);
        } else {
            for (int p = 0; p < 6; ++p) {
                if (Bitboards::get_bit(pieces[them][p], to)) {
                    Bitboards::clear_bit(pieces[them][p], to);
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

    if (flags == KING_CASTLE) {
        if (us == WHITE) { Bitboards::clear_bit(pieces[WHITE][ROOK], H1); Bitboards::set_bit(pieces[WHITE][ROOK], F1); }
        else             { Bitboards::clear_bit(pieces[BLACK][ROOK], H8); Bitboards::set_bit(pieces[BLACK][ROOK], F8); }
    } else if (flags == QUEEN_CASTLE) {
        if (us == WHITE) { Bitboards::clear_bit(pieces[WHITE][ROOK], A1); Bitboards::set_bit(pieces[WHITE][ROOK], D1); }
        else             { Bitboards::clear_bit(pieces[BLACK][ROOK], A8); Bitboards::set_bit(pieces[BLACK][ROOK], D8); }
    }

    en_passant = NO_SQUARE;
    if (flags == DOUBLE_PAWN_PUSH) {
        en_passant = static_cast<Square>((from + to) / 2);
    }

    if (ptr == KING) {
        castling_rights &= (us == WHITE) ? 12 : 3;
    }
    if (from == A1 || to == A1) castling_rights &= ~2;
    if (from == H1 || to == H1) castling_rights &= ~1;
    if (from == A8 || to == A8) castling_rights &= ~8;
    if (from == H8 || to == H8) castling_rights &= ~4;

    side_to_move = them;
    if (us == BLACK) full_move_number++;
    
    if (ptr == PAWN || m.is_capture()) half_move_clock = 0;
    else half_move_clock++;

    update_composite_bitboards();

    Square king_sq = get_king_square(us);
    if (MoveGen::is_square_attacked(*this, king_sq, them)) return false;

    if (flags == KING_CASTLE || flags == QUEEN_CASTLE) {
        if (MoveGen::is_square_attacked(*this, from, them)) return false;
        Square passing_sq = (flags == KING_CASTLE) ? static_cast<Square>(from + 1) : static_cast<Square>(from - 1);
        if (MoveGen::is_square_attacked(*this, passing_sq, them)) return false;
    }

    return true;
}

void Board::make_null_move() {
    en_passant = NO_SQUARE;
    side_to_move = (side_to_move == WHITE) ? BLACK : WHITE;
    if (side_to_move == WHITE) full_move_number++;
    half_move_clock++;
}
