#pragma once
#include "chess.h"

// ─────────────────────────────────────────────────────────────────────────────
//  Piece values (centipawns)
// ─────────────────────────────────────────────────────────────────────────────
static const int PIECE_VALUE[6] = { 100, 320, 330, 500, 900, 20000 };

// ─────────────────────────────────────────────────────────────────────────────
//  Piece-square tables (from White's perspective, rank 1 = index 0)
// ─────────────────────────────────────────────────────────────────────────────
// clang-format off
static const int PST_PAWN[64] = {
     0,  0,  0,  0,  0,  0,  0,  0,
    50, 50, 50, 50, 50, 50, 50, 50,
    10, 10, 20, 30, 30, 20, 10, 10,
     5,  5, 10, 25, 25, 10,  5,  5,
     0,  0,  0, 20, 20,  0,  0,  0,
     5, -5,-10,  0,  0,-10, -5,  5,
     5, 10, 10,-20,-20, 10, 10,  5,
     0,  0,  0,  0,  0,  0,  0,  0
};
static const int PST_KNIGHT[64] = {
    -50,-40,-30,-30,-30,-30,-40,-50,
    -40,-20,  0,  0,  0,  0,-20,-40,
    -30,  0, 10, 15, 15, 10,  0,-30,
    -30,  5, 15, 20, 20, 15,  5,-30,
    -30,  0, 15, 20, 20, 15,  0,-30,
    -30,  5, 10, 15, 15, 10,  5,-30,
    -40,-20,  0,  5,  5,  0,-20,-40,
    -50,-40,-30,-30,-30,-30,-40,-50
};
static const int PST_BISHOP[64] = {
    -20,-10,-10,-10,-10,-10,-10,-20,
    -10,  0,  0,  0,  0,  0,  0,-10,
    -10,  0,  5, 10, 10,  5,  0,-10,
    -10,  5,  5, 10, 10,  5,  5,-10,
    -10,  0, 10, 10, 10, 10,  0,-10,
    -10, 10, 10, 10, 10, 10, 10,-10,
    -10,  5,  0,  0,  0,  0,  5,-10,
    -20,-10,-10,-10,-10,-10,-10,-20
};
static const int PST_ROOK[64] = {
     0,  0,  0,  0,  0,  0,  0,  0,
     5, 10, 10, 10, 10, 10, 10,  5,
    -5,  0,  0,  0,  0,  0,  0, -5,
    -5,  0,  0,  0,  0,  0,  0, -5,
    -5,  0,  0,  0,  0,  0,  0, -5,
    -5,  0,  0,  0,  0,  0,  0, -5,
    -5,  0,  0,  0,  0,  0,  0, -5,
     0,  0,  0,  5,  5,  0,  0,  0
};
static const int PST_QUEEN[64] = {
    -20,-10,-10, -5, -5,-10,-10,-20,
    -10,  0,  0,  0,  0,  0,  0,-10,
    -10,  0,  5,  5,  5,  5,  0,-10,
     -5,  0,  5,  5,  5,  5,  0, -5,
      0,  0,  5,  5,  5,  5,  0, -5,
    -10,  5,  5,  5,  5,  5,  0,-10,
    -10,  0,  5,  0,  0,  0,  0,-10,
    -20,-10,-10, -5, -5,-10,-10,-20
};
static const int PST_KING_MG[64] = {
    -30,-40,-40,-50,-50,-40,-40,-30,
    -30,-40,-40,-50,-50,-40,-40,-30,
    -30,-40,-40,-50,-50,-40,-40,-30,
    -30,-40,-40,-50,-50,-40,-40,-30,
    -20,-30,-30,-40,-40,-30,-30,-20,
    -10,-20,-20,-20,-20,-20,-20,-10,
     20, 20,  0,  0,  0,  0, 20, 20,
     20, 30, 10,  0,  0, 10, 30, 20
};
static const int PST_KING_EG[64] = {
    -50,-40,-30,-20,-20,-30,-40,-50,
    -30,-20,-10,  0,  0,-10,-20,-30,
    -30,-10, 20, 30, 30, 20,-10,-30,
    -30,-10, 30, 40, 40, 30,-10,-30,
    -30,-10, 30, 40, 40, 30,-10,-30,
    -30,-10, 20, 30, 30, 20,-10,-30,
    -30,-30,  0,  0,  0,  0,-30,-30,
    -50,-30,-30,-30,-30,-30,-30,-50
};
// clang-format on

static const int* PST[6] = {
    PST_PAWN, PST_KNIGHT, PST_BISHOP,
    PST_ROOK, PST_QUEEN,  PST_KING_MG
};

// Mirror for black (rank 8 perspective)
static int mirror(int sq) { return (7 - sq/8)*8 + sq%8; }

// Material + PST score from scratch
static int evaluate(const Board& b) {
    int score = 0;
    int material = 0;

    // Check material for game phase
    for (int c = 0; c < 2; c++) {
        for (int p = KNIGHT; p <= QUEEN; p++) {
            material += __builtin_popcountll(b.pieces[c][p]) * PIECE_VALUE[p];
        }
    }
    bool endgame = material < 2600; // roughly Q+minor on each side

    for (int sq = 0; sq < 64; sq++) {
        int pt = b.mailbox[sq];
        if (pt == NONE_PIECE) continue;
        Color c = b.mailboxColor[sq];
        int val = PIECE_VALUE[pt];
        int pstSq = (c == WHITE) ? sq : mirror(sq);
        int pst;
        if (pt == KING) pst = endgame ? PST_KING_EG[pstSq] : PST_KING_MG[pstSq];
        else pst = PST[pt][pstSq];
        int contrib = val + pst;
        score += (c == WHITE) ? contrib : -contrib;
    }

    // Bishop pair bonus
    if (__builtin_popcountll(b.pieces[WHITE][BISHOP]) >= 2) score += 30;
    if (__builtin_popcountll(b.pieces[BLACK][BISHOP]) >= 2) score -= 30;

    return b.sideToMove == WHITE ? score : -score;
}

// MVV-LVA move ordering score
static int mvvLva(const Move& m) {
    if (m.isCapture()) {
        return PIECE_VALUE[m.captured()] * 10 - PIECE_VALUE[m.piece()];
    }
    return 0;
}
