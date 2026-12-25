#pragma once
#include "types.h"
#include <bit>
#include <cstdint>
#include <string>

namespace Bitboards {
    inline void set_bit(Bitboard& bb, Square sq) { bb |= (1ULL << sq); }
    inline void clear_bit(Bitboard& bb, Square sq) { bb &= ~(1ULL << sq); }
    inline bool get_bit(Bitboard bb, Square sq) { return (bb & (1ULL << sq)) != 0; }
    inline int count_bits(Bitboard bb) { return std::popcount(bb); }
    inline int lsb(Bitboard bb) { return std::countr_zero(bb); }
    inline int pop_lsb(Bitboard& bb) {
        int sq = lsb(bb);
        bb &= bb - 1;
        return sq;
    }
    void print(Bitboard bb);
}

constexpr uint8_t EMPTY_SQ = 12;

struct UndoState {
    uint64_t hash;
    uint64_t pawn_hash;
    uint64_t minor_hash;
    int psqt_mg;
    int psqt_eg;
    int phase;
    int castling_rights;
    Square en_passant;
    int half_move_clock;
    int full_move_number;
    uint8_t captured_piece; // 0..11 or EMPTY_SQ
    uint8_t moved_piece;    // 0..11
};

class Board {
public:
    Bitboard pieces[2][6] = {{0}};
    Bitboard colors[2] = {0};
    Bitboard all_pieces = 0;

    // 0..5 = White P..K, 6..11 = Black P..K, 12 = EMPTY_SQ
    uint8_t mailbox[64] = {
        12,12,12,12,12,12,12,12, 12,12,12,12,12,12,12,12,
        12,12,12,12,12,12,12,12, 12,12,12,12,12,12,12,12,
        12,12,12,12,12,12,12,12, 12,12,12,12,12,12,12,12,
        12,12,12,12,12,12,12,12, 12,12,12,12,12,12,12,12
    };

    Color side_to_move = WHITE;
    Square en_passant = NO_SQUARE;
    int castling_rights = 0;
    int half_move_clock = 0;
    int full_move_number = 1;

    uint64_t hash = 0;
    uint64_t pawn_hash = 0;
    uint64_t minor_hash = 0;

    // Incremental white-perspective PSQT+material totals and game phase.
    int psqt_mg = 0;
    int psqt_eg = 0;
    int phase = 0;

    bool load_fen(const std::string& fen);

    bool make_move(const class Move& m, UndoState& undo);
    void unmake_move(const class Move& m, const UndoState& undo);
    bool make_move(const class Move& m);

    void make_null_move(UndoState& undo);
    void unmake_null_move(const UndoState& undo);
    void make_null_move();

    bool is_pseudo_legal(const class Move& m) const;

    Square get_king_square(Color c) const;
    bool is_insufficient_material() const;

    inline PieceType piece_at(Color c, Square sq) const {
        uint8_t pc = mailbox[sq];
        if (pc == EMPTY_SQ || (pc / 6) != static_cast<int>(c)) return NO_PIECE_TYPE;
        return static_cast<PieceType>(pc % 6);
    }

    inline PieceType piece_type_at(Square sq) const {
        uint8_t pc = mailbox[sq];
        return (pc == EMPTY_SQ) ? NO_PIECE_TYPE : static_cast<PieceType>(pc % 6);
    }

    void print() const;

    static const std::string START_FEN;

private:
    void update_composite_bitboards();
    void recompute_incremental();
};
