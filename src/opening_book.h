#pragma once
#include "chess.h"
#include <unordered_map>
#include <vector>
#include <random>
#include <optional>

// ─────────────────────────────────────────────────────────────────────────────
//  Opening Book  –  stored as Zobrist key → list of moves
// ─────────────────────────────────────────────────────────────────────────────
class OpeningBook {
public:
    OpeningBook() { build(); }

    std::optional<Move> probe(const Board& board) {
        auto it = book.find(board.zobristKey);
        if (it == book.end() || it->second.empty()) return std::nullopt;
        // Pick a weighted-random move from book
        std::mt19937 rng(std::random_device{}());
        std::uniform_int_distribution<size_t> dist(0, it->second.size()-1);
        return it->second[dist(rng)];
    }

private:
    std::unordered_map<ZobristKey, std::vector<Move>> book;

    // Play a sequence of UCI moves from the start position and record each position
    void addLine(std::vector<std::string> ucis) {
        Board b;
        for (auto& uci : ucis) {
            auto moves = b.generateMoves();
            Move found;
            bool legal = false;
            for (auto& m : moves) {
                if (m.toUCI() == uci) {
                    // Verify it's legal (doesn't leave king in check)
                    Board tmp = b;
                    tmp.makeMove(m);
                    if (!tmp.isInCheck(b.sideToMove)) {
                        found = m; legal = true; break;
                    }
                }
            }
            if (!legal) break;
            book[b.zobristKey].push_back(found);
            b.makeMove(found);
        }
    }

    void build() {
        // ── e4 openings ──────────────────────────────────────────────────────
        // Ruy Lopez
        addLine({"e2e4","e7e5","g1f3","b8c6","f1b5"});
        addLine({"e2e4","e7e5","g1f3","b8c6","f1b5","a7a6","b5a4","g8f6"});
        addLine({"e2e4","e7e5","g1f3","b8c6","f1b5","a7a6","b5a4","g8f6","e1g1","f8e7","f1e1","b7b5","a4b3","e8g8"});
        // Italian
        addLine({"e2e4","e7e5","g1f3","b8c6","f1c4"});
        addLine({"e2e4","e7e5","g1f3","b8c6","f1c4","f8c5","b2b4"});
        // Sicilian
        addLine({"e2e4","c7c5"});
        addLine({"e2e4","c7c5","g1f3","d7d6","d2d4","c5d4","f3d4","g8f6","b1c3"});
        addLine({"e2e4","c7c5","g1f3","b8c6","d2d4","c5d4","f3d4"});
        addLine({"e2e4","c7c5","b1c3","b8c6","g2g3","g7g6","f1g2","f8g7"});
        // French
        addLine({"e2e4","e7e6","d2d4","d7d5"});
        addLine({"e2e4","e7e6","d2d4","d7d5","b1c3","g8f6","c1g5"});
        addLine({"e2e4","e7e6","d2d4","d7d5","e4e5","c7c5"});
        // Caro-Kann
        addLine({"e2e4","c7c6","d2d4","d7d5","b1c3","d5e4","c3e4"});
        // Pirc
        addLine({"e2e4","d7d6","d2d4","g8f6","b1c3","g7g6"});
        // King's Gambit
        addLine({"e2e4","e7e5","f2f4"});
        addLine({"e2e4","e7e5","f2f4","e5f4","g1f3"});
        // Scotch
        addLine({"e2e4","e7e5","g1f3","b8c6","d2d4","e5d4","f3d4"});
        // Four Knights
        addLine({"e2e4","e7e5","g1f3","b8c6","b1c3","g8f6"});

        // ── d4 openings ──────────────────────────────────────────────────────
        // Queen's Gambit Declined
        addLine({"d2d4","d7d5","c2c4","e7e6","b1c3","g8f6","c1g5"});
        addLine({"d2d4","d7d5","c2c4","e7e6","b1c3","g8f6","g1f3","f8e7","e2e3","e8g8","f1d3"});
        // Queen's Gambit Accepted
        addLine({"d2d4","d7d5","c2c4","d5c4","g1f3","g8f6","e2e3"});
        // King's Indian
        addLine({"d2d4","g8f6","c2c4","g7g6","b1c3","f8g7","e2e4","d7d6","g1f3","e8g8","f1e2"});
        addLine({"d2d4","g8f6","c2c4","g7g6","b1c3","f8g7","e2e4","d7d6","g1f3","e8g8","f1e2","e7e5","e1g1"});
        // Nimzo-Indian
        addLine({"d2d4","g8f6","c2c4","e7e6","b1c3","f8b4"});
        addLine({"d2d4","g8f6","c2c4","e7e6","b1c3","f8b4","e2e3","e8g8","f1d3","d7d5"});
        // Queen's Indian
        addLine({"d2d4","g8f6","c2c4","e7e6","g1f3","b7b6","g2g3","c8b7","f1g2"});
        // Grünfeld
        addLine({"d2d4","g8f6","c2c4","g7g6","b1c3","d7d5","c4d5","f6d5","e2e4","d5c3","b2c3","f8g7"});
        // Slav
        addLine({"d2d4","d7d5","c2c4","c7c6","g1f3","g8f6","b1c3"});
        // Dutch
        addLine({"d2d4","f7f5","g2g3","g8f6","f1g2","g7g6","g1f3","f8g7"});

        // ── c4 (English) ─────────────────────────────────────────────────────
        addLine({"c2c4","e7e5","b1c3","g8f6","g1f3","b8c6","g2g3","f8b4"});
        addLine({"c2c4","c7c5","g1f3","g8f6","b1c3","b8c6"});

        // ── Nf3 ──────────────────────────────────────────────────────────────
        addLine({"g1f3","d7d5","d2d4","g8f6","c2c4","e7e6"});
        addLine({"g1f3","g8f6","c2c4","g7g6","g2g3","f8g7","f1g2","e8g8"});

        std::cout << "[Book] Loaded " << book.size() << " positions\n";
    }
};
