#pragma once
#include "types.h"
#include "board.h"
#include "move.h"
#include <cstdint>

enum HashFlag : uint8_t {
    HASH_EXACT = 0,
    HASH_ALPHA = 1,
    HASH_BETA = 2
};

struct TTEntry {
    uint64_t key;
    int score;
    int depth;
    HashFlag flag;
    uint16_t move_data;
};

namespace TT {
    extern uint64_t piece_keys[2][6][64]; // [Color][Piece][Square]
    extern uint64_t side_key;
    extern uint64_t castling_keys[16];
    extern uint64_t ep_keys[64];

    void init();
    uint64_t generate_hash(const Board& board);

    void clear();
    void record(uint64_t key, int depth, int score, HashFlag flag, Move move);
    bool probe(uint64_t key, int depth, int alpha, int beta, int& return_score, Move& return_move);
}
