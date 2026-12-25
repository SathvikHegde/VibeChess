#pragma once
#include "types.h"
#include "board.h"
#include "move.h"
#include <atomic>
#include <cstdint>

enum HashFlag : uint8_t {
    HASH_EXACT = 0,
    HASH_ALPHA = 1,
    HASH_BETA = 2
};

// Lockless XOR-verified transposition table entry (16 bytes, safe for concurrent Lazy SMP access).
struct TTEntry {
    std::atomic<uint64_t> key{0};
    std::atomic<uint64_t> data{0};
};

namespace TT {
    extern uint64_t piece_keys[2][6][64]; // [Color][Piece][Square]
    extern uint64_t side_key;
    extern uint64_t castling_keys[16];
    extern uint64_t ep_keys[64];

    void init();
    void resize(size_t mb);
    uint64_t generate_hash(const Board& board);

    void clear();
    void new_search();
    void record(uint64_t key, int depth, int score, HashFlag flag, Move move, int ply = 0);
    bool probe(uint64_t key, int depth, int alpha, int beta, int ply, int& return_score, Move& return_move, bool allow_cutoff = true);
}
