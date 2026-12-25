#include "tt.h"
#include <algorithm>
#include <memory>
#include <random>

namespace TT {
    uint64_t piece_keys[2][6][64];
    uint64_t side_key;
    uint64_t castling_keys[16];
    uint64_t ep_keys[64];

    // Power-of-two number of 64-byte buckets (4 entries each). Default: 16 MB = 262144 buckets.
    size_t num_buckets = 1ULL << 18;
    size_t bucket_mask = num_buckets - 1;
    std::unique_ptr<TTBucket[]> table;
    std::atomic<uint8_t> current_generation{0};

    constexpr int MATE_SCORE_THRESHOLD = 31000;

    // Bit layout of TTEntry::data (64 bits total):
    //   bits  0-15: move_data   (uint16_t)
    //   bits 16-31: score       (int16_t)
    //   bits 32-47: static_eval (int16_t, TT_NO_EVAL = 32767 if unknown)
    //   bits 48-55: depth       (int8_t, -1 = empty, 0..127)
    //   bits 56-57: flag        (2 bits: HashFlag 0..3)
    //   bit     58: pv          (1 bit: was PV node)
    //   bits 59-63: gen         (5 bits: 0..31)
    static inline uint64_t pack_entry(uint16_t move_data, int score, int static_eval, int depth, HashFlag flag, bool is_pv, uint8_t gen) {
        int c_score = std::clamp(score, -32767, 32767);
        int c_eval = (static_eval == TT_NO_EVAL) ? TT_NO_EVAL : std::clamp(static_eval, -32766, 32766);
        int c_depth = std::clamp(depth, -1, 127);
        return static_cast<uint64_t>(move_data)
             | (static_cast<uint64_t>(static_cast<uint16_t>(static_cast<int16_t>(c_score))) << 16)
             | (static_cast<uint64_t>(static_cast<uint16_t>(static_cast<int16_t>(c_eval))) << 32)
             | (static_cast<uint64_t>(static_cast<uint8_t>(static_cast<int8_t>(c_depth))) << 48)
             | (static_cast<uint64_t>(static_cast<uint8_t>(flag) & 0x3U) << 56)
             | (static_cast<uint64_t>(is_pv ? 1U : 0U) << 58)
             | (static_cast<uint64_t>(gen & 0x1FU) << 59);
    }

    static inline uint16_t unpack_move(uint64_t d) { return static_cast<uint16_t>(d & 0xFFFFULL); }
    static inline int unpack_score(uint64_t d) { return static_cast<int>(static_cast<int16_t>((d >> 16) & 0xFFFFULL)); }
    static inline int unpack_eval(uint64_t d) { return static_cast<int>(static_cast<int16_t>((d >> 32) & 0xFFFFULL)); }
    static inline int unpack_depth(uint64_t d) { return static_cast<int>(static_cast<int8_t>((d >> 48) & 0xFFULL)); }
    static inline HashFlag unpack_flag(uint64_t d) { return static_cast<HashFlag>((d >> 56) & 0x3ULL); }
    static inline bool unpack_pv(uint64_t d) { return ((d >> 58) & 0x1ULL) != 0; }
    static inline uint8_t unpack_gen(uint64_t d) { return static_cast<uint8_t>((d >> 59) & 0x1FULL); }

    static inline int score_to_tt(int score, int ply) {
        if (score >= MATE_SCORE_THRESHOLD) return score + ply;
        if (score <= -MATE_SCORE_THRESHOLD) return score - ply;
        return score;
    }

    static inline int score_from_tt(int score, int ply) {
        if (score >= MATE_SCORE_THRESHOLD) return score - ply;
        if (score <= -MATE_SCORE_THRESHOLD) return score + ply;
        return score;
    }

    uint64_t rand64() {
        static std::mt19937_64 mt(0x12345678ULL);
        return mt();
    }

    void init() {
        for (int c = 0; c < 2; ++c) {
            for (int p = 0; p < 6; ++p) {
                for (int sq = 0; sq < 64; ++sq) {
                    piece_keys[c][p][sq] = rand64();
                }
            }
        }
        side_key = rand64();
        for (int i = 0; i < 16; ++i) castling_keys[i] = rand64();
        for (int i = 0; i < 64; ++i) ep_keys[i] = rand64();
        resize(16);
    }

    void resize(size_t mb) {
        mb = std::clamp<size_t>(mb, 1, 1024);
        size_t target_buckets = (mb * 1024ULL * 1024ULL) / sizeof(TTBucket);
        size_t pow2_buckets = 1;
        while ((pow2_buckets << 1) <= target_buckets) {
            pow2_buckets <<= 1;
        }
        num_buckets = pow2_buckets;
        bucket_mask = num_buckets - 1;
        table = std::make_unique<TTBucket[]>(num_buckets);
        clear();
    }

    void clear() {
        const uint64_t empty_data = pack_entry(0, 0, TT_NO_EVAL, -1, HASH_NONE, false, 0);
        current_generation.store(0, std::memory_order_relaxed);
        for (size_t b = 0; b < num_buckets; ++b) {
            for (int i = 0; i < TT_BUCKET_SIZE; ++i) {
                table[b].entries[i].data.store(empty_data, std::memory_order_relaxed);
                table[b].entries[i].key.store(0ULL, std::memory_order_relaxed);
            }
        }
    }

    void new_search() {
        current_generation.fetch_add(1, std::memory_order_relaxed);
    }

    void prefetch(uint64_t key) {
#if defined(__GNUC__) || defined(__clang__)
        __builtin_prefetch(&table[key & bucket_mask]);
#else
        (void)key;
#endif
    }

    uint64_t generate_hash(const Board& board) {
        uint64_t h = 0;
        for (int c = 0; c < 2; ++c) {
            Color us = static_cast<Color>(c);
            for (int p = 0; p < 6; ++p) {
                Bitboard b = board.pieces[us][p];
                while (b) {
                    int sq = Bitboards::pop_lsb(b);
                    h ^= piece_keys[us][p][sq];
                }
            }
        }
        if (board.side_to_move == BLACK) h ^= side_key;
        h ^= castling_keys[board.castling_rights];
        if (board.en_passant != NO_SQUARE) {
            h ^= ep_keys[board.en_passant];
        }
        return h;
    }

    uint64_t generate_pawn_hash(const Board& board) {
        uint64_t h = 0;
        for (int c = 0; c < 2; ++c) {
            Color us = static_cast<Color>(c);
            Bitboard b = board.pieces[us][PAWN];
            while (b) {
                int sq = Bitboards::pop_lsb(b);
                h ^= piece_keys[us][PAWN][sq];
            }
        }
        return h;
    }

    void record(uint64_t key, int depth, int score, int static_eval, HashFlag flag, Move move, int ply, bool is_pv) {
        TTBucket& bucket = table[key & bucket_mask];
        const uint8_t gen = current_generation.load(std::memory_order_relaxed) & 0x1FU;

        int replace_idx = 0;
        int worst_value = 100000;

        for (int i = 0; i < TT_BUCKET_SIZE; ++i) {
            TTEntry& e = bucket.entries[i];
            const uint64_t old_data = e.data.load(std::memory_order_relaxed);
            const uint64_t old_key = e.key.load(std::memory_order_relaxed);
            const int old_depth = unpack_depth(old_data);

            // Empty slot: take immediately.
            if (old_depth < 0) {
                replace_idx = i;
                break;
            }

            // Same position: update in place (protect deeper entry from shallow non-exact overwrite).
            if ((old_key ^ old_data) == key) {
                if (flag != HASH_EXACT && depth < old_depth - 2) {
                    if (unpack_move(old_data) != 0 || move.is_null()) {
                        return;
                    }
                }
                uint16_t move_data = move.is_null() ? unpack_move(old_data) : move.raw();
                int eval_to_store = (static_eval == TT_NO_EVAL) ? unpack_eval(old_data) : static_eval;
                bool store_pv = is_pv || unpack_pv(old_data);
                int norm_score = score_to_tt(score, ply);
                uint64_t packed = pack_entry(move_data, norm_score, eval_to_store, depth, flag, store_pv, gen);
                e.data.store(packed, std::memory_order_relaxed);
                e.key.store(key ^ packed, std::memory_order_relaxed);
                return;
            }

            // Replacement score: prefer keeping deep, fresh entries.
            const uint8_t old_gen = unpack_gen(old_data);
            const int age_diff = static_cast<int>((gen - old_gen) & 0x1FU);
            const int value = old_depth - 4 * age_diff;
            if (value < worst_value) {
                worst_value = value;
                replace_idx = i;
            }
        }

        TTEntry& target = bucket.entries[replace_idx];
        uint64_t packed = pack_entry(move.raw(), score_to_tt(score, ply), static_eval, depth, flag, is_pv, gen);
        target.data.store(packed, std::memory_order_relaxed);
        target.key.store(key ^ packed, std::memory_order_relaxed);
    }

    bool probe(uint64_t key, int& tt_depth, int& tt_score, int& tt_eval, HashFlag& tt_flag, Move& tt_move, int ply, bool* out_pv) {
        TTBucket& bucket = table[key & bucket_mask];
        for (int i = 0; i < TT_BUCKET_SIZE; ++i) {
            TTEntry& e = bucket.entries[i];
            const uint64_t d = e.data.load(std::memory_order_relaxed);
            const uint64_t k = e.key.load(std::memory_order_relaxed);
            if ((k ^ d) == key) {
                int entry_depth = unpack_depth(d);
                if (entry_depth < 0) continue;
                tt_depth = entry_depth;
                tt_score = score_from_tt(unpack_score(d), ply);
                tt_eval = unpack_eval(d);
                tt_flag = unpack_flag(d);
                tt_move = Move(unpack_move(d));
                if (out_pv) *out_pv = unpack_pv(d);
                return true;
            }
        }
        return false;
    }
}
