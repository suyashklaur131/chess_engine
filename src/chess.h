#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <array>
#include <unordered_map>
#include <optional>
#include <iostream>
#include <sstream>

// ─────────────────────────────────────────────────────────────────────────────
//  Types & Constants
// ─────────────────────────────────────────────────────────────────────────────
using Bitboard = uint64_t;
using ZobristKey = uint64_t;

constexpr int INF = 1000000;
constexpr int MATE_SCORE = 900000;
constexpr int MAX_PLY = 64;
constexpr int TT_SIZE = (1 << 22); // ~4M entries

enum Color { WHITE = 0, BLACK = 1 };
enum PieceType { PAWN = 0, KNIGHT, BISHOP, ROOK, QUEEN, KING, NONE_PIECE };
enum Square {
    A1,B1,C1,D1,E1,F1,G1,H1,
    A2,B2,C2,D2,E2,F2,G2,H2,
    A3,B3,C3,D3,E3,F3,G3,H3,
    A4,B4,C4,D4,E4,F4,G4,H4,
    A5,B5,C5,D5,E5,F5,G5,H5,
    A6,B6,C6,D6,E6,F6,G6,H6,
    A7,B7,C7,D7,E7,F7,G7,H7,
    A8,B8,C8,D8,E8,F8,G8,H8,
    NO_SQ
};

// Castle rights bits
constexpr int CASTLE_WK = 1;
constexpr int CASTLE_WQ = 2;
constexpr int CASTLE_BK = 4;
constexpr int CASTLE_BQ = 8;

// ─────────────────────────────────────────────────────────────────────────────
//  Move encoding  (32-bit)
//  bits 0-5:   from square
//  bits 6-11:  to square
//  bits 12-14: piece type
//  bits 15-17: captured piece type
//  bits 18-20: promotion piece type
//  bit  21:    en-passant flag
//  bit  22:    castling flag
// ─────────────────────────────────────────────────────────────────────────────
struct Move {
    uint32_t data = 0;

    Move() = default;
    Move(int from, int to, int piece, int captured = NONE_PIECE,
         int promo = NONE_PIECE, bool ep = false, bool castle = false)
    {
        data = (uint32_t)from
             | ((uint32_t)to      << 6)
             | ((uint32_t)piece   << 12)
             | ((uint32_t)captured<< 15)
             | ((uint32_t)promo   << 18)
             | ((uint32_t)ep      << 21)
             | ((uint32_t)castle  << 22);
    }

    int from()     const { return  data & 0x3F; }
    int to()       const { return (data >>  6) & 0x3F; }
    int piece()    const { return (data >> 12) & 0x07; }
    int captured() const { return (data >> 15) & 0x07; }
    int promo()    const { return (data >> 18) & 0x07; }
    bool isEP()    const { return (data >> 21) & 1; }
    bool isCastle()const { return (data >> 22) & 1; }
    bool isCapture()const{ return captured() != NONE_PIECE || isEP(); }
    bool isPromo() const { return promo() != NONE_PIECE; }
    bool isNull()  const { return data == 0; }

    bool operator==(const Move& o) const { return data == o.data; }
    bool operator!=(const Move& o) const { return data != o.data; }

    std::string toUCI() const;
};

// ─────────────────────────────────────────────────────────────────────────────
//  Board state
// ─────────────────────────────────────────────────────────────────────────────
struct BoardState {
    int castleRights = 0;
    int epSquare = NO_SQ;
    int halfmoveClock = 0;
    int capturedPiece = NONE_PIECE;
    ZobristKey zobrist = 0;
};

// ─────────────────────────────────────────────────────────────────────────────
//  Transposition Table
// ─────────────────────────────────────────────────────────────────────────────
enum TTFlag { TT_EXACT, TT_LOWER, TT_UPPER };

struct TTEntry {
    ZobristKey key = 0;
    int score = 0;
    Move best;
    int8_t depth = 0;
    uint8_t flag = TT_EXACT;
    bool valid = false;
};

struct TranspositionTable {
    std::vector<TTEntry> table;
    TranspositionTable() : table(TT_SIZE) {}
    void clear() { std::fill(table.begin(), table.end(), TTEntry{}); }
    TTEntry* probe(ZobristKey key) {
        auto& e = table[key % TT_SIZE];
        return (e.valid && e.key == key) ? &e : nullptr;
    }
    void store(ZobristKey key, int score, Move best, int depth, TTFlag flag) {
        auto& e = table[key % TT_SIZE];
        if (!e.valid || e.depth <= depth || flag == TT_EXACT) {
            e = {key, score, best, (int8_t)depth, (uint8_t)flag, true};
        }
    }
};

// ─────────────────────────────────────────────────────────────────────────────
//  Board class declaration
// ─────────────────────────────────────────────────────────────────────────────
class Board {
public:
    Bitboard pieces[2][6] = {};   // [color][piece type]
    Bitboard occupied[2] = {};
    Bitboard allOccupied = 0;

    int mailbox[64];              // piece type at each square, NONE_PIECE if empty
    Color mailboxColor[64];

    Color sideToMove = WHITE;
    int castleRights = 0;
    int epSquare = NO_SQ;
    int halfmoveClock = 0;
    int fullmoveNumber = 1;

    ZobristKey zobristKey = 0;
    std::vector<BoardState> history;

    Board();
    void setFEN(const std::string& fen);
    std::string toFEN() const;
    void print() const;

    void makeMove(Move m);
    void unmakeMove(Move m);

    std::vector<Move> generateMoves() const;
    std::vector<Move> generateCaptures() const;
    bool isInCheck(Color c) const;
    bool isSquareAttacked(int sq, Color by) const;
    bool isLegalMove(Move m) const;

    Bitboard attacksFrom(int sq, PieceType pt, Color c) const;
    Bitboard pawnAttacks(int sq, Color c) const;
    Bitboard knightAttacks(int sq) const;
    Bitboard bishopAttacks(int sq, Bitboard occ) const;
    Bitboard rookAttacks(int sq, Bitboard occ) const;
    Bitboard queenAttacks(int sq, Bitboard occ) const;
    Bitboard kingAttacks(int sq) const;

    // Zobrist keys exposed for null-move pruning in search
    ZobristKey zobristSide = 0;
    ZobristKey zobristEP[8] = {};

private:
    void initZobrist();
    void updateZobrist(int sq, Color c, PieceType pt, bool add);
    void placePiece(int sq, Color c, PieceType pt);
    void removePiece(int sq);
    ZobristKey zobristCastle[16] = {};
    ZobristKey zobristPiece[2][6][64] = {};
};
