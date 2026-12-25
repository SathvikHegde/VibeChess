#pragma once
#include "types.h"
#include "board.h"
#include "move.h"
#include <atomic>
#include <cstddef>
#include <cstdint>

enum HashFlag : uint8_t {
    HASH_NONE = 0,
    HASH_EXACT = 1,
    HASH_ALPHA = 2,
    HASH_BETA = 3
};

constexpr int TT_NO_EVAL = 32767;
constexpr int TT_BUCKET_SIZE = 4;

// Lockless XOR-verified transposition table entry (16 bytes).
// Four entries fit cleanly in a single 64-byte cache line.
struct TTEntry {
    std::atomic<uint64_t> key{0};
    std::atomic<uint64_t> data{0};
};

struct alignas(64) TTBucket {
    TTEntry entries[TT_BUCKET_SIZE];
};

namespace TT {
    extern uint64_t piece_keys[2][6][64]; // [Color][Piece][Square]
    extern uint64_t side_key;
    extern uint64_t castling_keys[16];
    extern uint64_t ep_keys[64];

    void init();
    void resize(size_t mb);
    uint64_t generate_hash(const Board& board);
    uint64_t generate_pawn_hash(const Board& board);

    void clear();
    void new_search();
    void prefetch(uint64_t key);
    void record(uint64_t key, int depth, int score, int static_eval, HashFlag flag, Move move, int ply = 0, bool is_pv = false);
    bool probe(uint64_t key, int& tt_depth, int& tt_score, int& tt_eval, HashFlag& tt_flag, Move& tt_move, int ply = 0, bool* out_pv = nullptr);
}
