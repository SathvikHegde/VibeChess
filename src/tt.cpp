#include "tt.h"
#include <algorithm>
#include <cstddef>
#include <memory>
#include <random>

namespace TT {
    uint64_t piece_keys[2][6][64];
    uint64_t side_key;
    uint64_t castling_keys[16];
    uint64_t ep_keys[64];

    // Power-of-two table size (default: 16 MB = 2^20 * 16 bytes)
    size_t tt_size = 1ULL << 20;
    size_t tt_mask = tt_size - 1;
    std::unique_ptr<TTEntry[]> table;
    std::atomic<uint8_t> current_generation{0};

    constexpr int MATE_SCORE_THRESHOLD = 31000;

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

    // Bit layout of TTEntry::data:
    //   bits  0-15: move_data (uint16_t)
    //   bits 16-31: score     (int16_t)
    //   bits 32-47: depth     (int16_t)
    //   bits 48-55: flag      (uint8_t)
    //   bits 56-63: gen       (uint8_t)
    static inline uint64_t pack_entry(uint16_t move_data, int score, int depth, HashFlag flag, uint8_t gen) {
        int clamped_score = std::clamp(score, -32767, 32767);
        int clamped_depth = std::clamp(depth, -1, 32767);
        return static_cast<uint64_t>(move_data)
             | (static_cast<uint64_t>(static_cast<uint16_t>(static_cast<int16_t>(clamped_score))) << 16)
             | (static_cast<uint64_t>(static_cast<uint16_t>(static_cast<int16_t>(clamped_depth))) << 32)
             | (static_cast<uint64_t>(static_cast<uint8_t>(flag)) << 48)
             | (static_cast<uint64_t>(gen) << 56);
    }

    static inline uint16_t unpack_move(uint64_t d) { return static_cast<uint16_t>(d & 0xFFFFULL); }
    static inline int unpack_score(uint64_t d) { return static_cast<int>(static_cast<int16_t>((d >> 16) & 0xFFFFULL)); }
    static inline int unpack_depth(uint64_t d) { return static_cast<int>(static_cast<int16_t>((d >> 32) & 0xFFFFULL)); }
    static inline HashFlag unpack_flag(uint64_t d) { return static_cast<HashFlag>((d >> 48) & 0xFFULL); }
    static inline uint8_t unpack_gen(uint64_t d) { return static_cast<uint8_t>((d >> 56) & 0xFFULL); }

    // Fast pseudo-random number generator for Zobrist keys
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
        size_t target_entries = (mb * 1024ULL * 1024ULL) / sizeof(TTEntry);
        size_t pow2_entries = 1;
        while ((pow2_entries << 1) <= target_entries) {
            pow2_entries <<= 1;
        }
        tt_size = pow2_entries;
        tt_mask = tt_size - 1;
        table = std::make_unique<TTEntry[]>(tt_size);
        clear();
    }

    void clear() {
        const uint64_t empty_data = pack_entry(0, 0, -1, HASH_ALPHA, 0);
        current_generation.store(0, std::memory_order_relaxed);
        for (size_t i = 0; i < tt_size; ++i) {
            table[i].data.store(empty_data, std::memory_order_relaxed);
            table[i].key.store(0ULL, std::memory_order_relaxed);
        }
    }

    void new_search() {
        current_generation.fetch_add(1, std::memory_order_relaxed);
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

    void record(uint64_t key, int depth, int score, HashFlag flag, Move move, int ply) {
        TTEntry& entry = table[key & tt_mask];
        const uint8_t gen = current_generation.load(std::memory_order_relaxed);

        const uint64_t old_data = entry.data.load(std::memory_order_relaxed);
        const uint64_t old_key = entry.key.load(std::memory_order_relaxed);
        const bool same_pos = ((old_key ^ old_data) == key);
        const int old_depth = unpack_depth(old_data);
        const uint8_t old_gen = unpack_gen(old_data);

        // Protect deeper same-generation entries from shallow q-search overwrites.
        if (!same_pos && old_gen == gen && depth < old_depth) {
            return;
        }
        if (same_pos && old_gen == gen && depth < old_depth && flag != HASH_EXACT) {
            return;
        }

        // Only preserve the previous move when updating the exact same position.
        uint16_t move_data = move.raw();
        if (move.is_null()) {
            move_data = same_pos ? unpack_move(old_data) : 0;
        }

        const int normalized_score = score_to_tt(score, ply);
        const uint64_t packed = pack_entry(move_data, normalized_score, depth, flag, gen);
        entry.data.store(packed, std::memory_order_relaxed);
        entry.key.store(key ^ packed, std::memory_order_relaxed);
    }

    bool probe(uint64_t key, int depth, int alpha, int beta, int ply, int& return_score, Move& return_move, bool allow_cutoff) {
        TTEntry& entry = table[key & tt_mask];
        const uint64_t d = entry.data.load(std::memory_order_relaxed);
        const uint64_t k = entry.key.load(std::memory_order_relaxed);

        if ((k ^ d) == key) {
            const int entry_depth = unpack_depth(d);
            if (entry_depth < 0) {
                return false;
            }
            return_move = Move(unpack_move(d));

            if (allow_cutoff && entry_depth >= depth) {
                const int entry_score = score_from_tt(unpack_score(d), ply);
                const HashFlag entry_flag = unpack_flag(d);
                if (entry_flag == HASH_EXACT) {
                    return_score = entry_score;
                    return true;
                }
                if (entry_flag == HASH_ALPHA && entry_score <= alpha) {
                    return_score = alpha;
                    return true;
                }
                if (entry_flag == HASH_BETA && entry_score >= beta) {
                    return_score = beta;
                    return true;
                }
            }
        }
        return false;
    }
}
