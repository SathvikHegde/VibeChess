#include "tt.h"
#include "search.h"
#include <random>
#include <vector>

namespace TT {
    uint64_t piece_keys[2][6][64];
    uint64_t side_key;
    uint64_t castling_keys[16];
    uint64_t ep_keys[64];

    // Number of elements in our hash table. (2^20 entries = ~1 million entries, ~16MB RAM)
    const int TT_SIZE = 1048576;
    std::vector<TTEntry> table;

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

        table.resize(TT_SIZE);
        clear();
    }

    void clear() {
        for (int i = 0; i < TT_SIZE; ++i) {
            table[i].key = 0;
            table[i].depth = -1;
            table[i].score = 0;
            table[i].flag = HASH_ALPHA;
            table[i].move_data = 0;
        }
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

    void record(uint64_t key, int depth, int score, HashFlag flag, Move move) {
        int index = key % TT_SIZE;
        // Always replace schema (simple but effective)
        table[index].key = key;
        table[index].depth = depth;
        table[index].score = score;
        table[index].flag = flag;
        if (move.from() != move.to()) {
            // Reconstruct the 16 bit Move integer from memory safely
            table[index].move_data = (move.flags() << 12) | (move.to() << 6) | move.from();
        }
    }

    bool probe(uint64_t key, int depth, int alpha, int beta, int& return_score, Move& return_move) {
        int index = key % TT_SIZE;
        TTEntry& entry = table[index];

        if (entry.key == key) {
            return_move = Move(
                static_cast<Square>(entry.move_data & 0x3F),
                static_cast<Square>((entry.move_data >> 6) & 0x3F),
                entry.move_data >> 12
            );

            if (entry.depth >= depth) {
                // Return exact evaluations
                if (entry.flag == HASH_EXACT) {
                    return_score = entry.score;
                    return true;
                }
                // Return lower bound optimizations
                if (entry.flag == HASH_ALPHA && entry.score <= alpha) {
                    return_score = alpha;
                    return true;
                }
                // Return upper bound optimizations
                if (entry.flag == HASH_BETA && entry.score >= beta) {
                    return_score = beta;
                    return true;
                }
            }
        }
        return false;
    }
}
