#pragma once
#include "chess.h"
#include "eval.h"
#include <algorithm>
#include <chrono>
#include <iostream>
#include <cstring>

// ─────────────────────────────────────────────────────────────────────────────
//  Search Engine — Alpha-Beta + Iterative Deepening + full pruning suite
// ─────────────────────────────────────────────────────────────────────────────
class Search {
public:
    TranspositionTable tt;

    long long nodes  = 0;
    long long ttHits = 0;
    long long qNodes = 0;

    int  maxDepth    = 0;
    Move bestMoveRoot;
    bool stopSearch  = false;

    Move killers[MAX_PLY][2];
    int  history[2][64][64];    // [color][from][to]
    Move counterMove[64][64];   // [prevFrom][prevTo]

    std::chrono::steady_clock::time_point startTime;
    double timeLimitSecs = 30.0;

    Search() { reset(); }

    void reset() { tt.clear(); clearForNewSearch(); }

    void clearForNewSearch() {
        nodes = 0; ttHits = 0; qNodes = 0; stopSearch = false;
        std::memset(killers,     0, sizeof(killers));
        std::memset(history,     0, sizeof(history));
        std::memset(counterMove, 0, sizeof(counterMove));
    }

    double elapsed() const {
        return std::chrono::duration<double>(
            std::chrono::steady_clock::now() - startTime).count();
    }

    bool outOfTime() {
        if ((nodes & 4095) == 0)
            if (elapsed() >= timeLimitSecs) { stopSearch = true; }
        return stopSearch;
    }

    // ─── Quiescence ──────────────────────────────────────────────────────────
    int quiesce(Board& board, int alpha, int beta, int ply) {
        qNodes++;
        if (outOfTime()) return 0;
        if (ply >= MAX_PLY - 1) return evaluate(board);

        int standPat = evaluate(board);
        if (standPat >= beta) return beta;
        if (standPat + 900 < alpha) return alpha;   // delta pruning
        if (standPat > alpha) alpha = standPat;

        auto caps = board.generateCaptures();
        std::sort(caps.begin(), caps.end(), [](const Move& a, const Move& b){
            return mvvLva(a) > mvvLva(b);
        });

        for (auto& m : caps) {
            board.makeMove(m);
            if (board.isInCheck(Color(board.sideToMove ^ 1))) {
                board.unmakeMove(m); continue;
            }
            int score = -quiesce(board, -beta, -alpha, ply + 1);
            board.unmakeMove(m);
            if (stopSearch) return 0;
            if (score >= beta) return beta;
            if (score > alpha) alpha = score;
        }
        return alpha;
    }

    // ─── Main Alpha-Beta ─────────────────────────────────────────────────────
    int alphaBeta(Board& board, int depth, int alpha, int beta,
                  int ply, Move prevMove = Move(), bool nullOk = true) {
        nodes++;
        if (outOfTime()) return 0;

        // Draw detection
        if (board.halfmoveClock >= 100) return 0;
        if (ply > 0) {
            ZobristKey cur = board.zobristKey;
            int lim = std::min((int)board.history.size(), board.halfmoveClock + 1);
            for (int i = (int)board.history.size()-2;
                 i >= (int)board.history.size()-lim; i -= 2) {
                if (i < 0) break;
                if (board.history[i].zobrist == cur) return 0;
            }
        }

        bool inCheck = board.isInCheck(board.sideToMove);
        if (inCheck) depth++;
        if (depth <= 0) return quiesce(board, alpha, beta, ply);

        bool pvNode   = (beta - alpha > 1);
        bool rootNode = (ply == 0);

        // TT probe
        TTEntry* tte = tt.probe(board.zobristKey);
        Move ttMove;
        if (tte) {
            ttMove = tte->best;
            if (!rootNode && tte->depth >= depth) {
                ttHits++;
                int s = tte->score;
                if (tte->flag == TT_EXACT) return s;
                if (tte->flag == TT_LOWER && s >= beta)  return s;
                if (tte->flag == TT_UPPER && s <= alpha) return s;
            }
        }

        int staticEval = evaluate(board);

        // Razoring
        if (!pvNode && !inCheck && depth == 1 && staticEval + 300 < alpha)
            return quiesce(board, alpha, beta, ply);

        // Null-move pruning
        if (nullOk && !inCheck && !pvNode && depth >= 3 && ply > 0
            && staticEval >= beta) {
            bool hasNonPawn = (board.pieces[board.sideToMove][KNIGHT] |
                               board.pieces[board.sideToMove][BISHOP] |
                               board.pieces[board.sideToMove][ROOK]   |
                               board.pieces[board.sideToMove][QUEEN]) != 0;
            if (hasNonPawn) {
                int R = 3 + depth / 6;
                // Make null move
                BoardState st;
                st.castleRights  = board.castleRights;
                st.epSquare      = board.epSquare;
                st.halfmoveClock = board.halfmoveClock;
                st.capturedPiece = NONE_PIECE;
                st.zobrist       = board.zobristKey;
                board.history.push_back(st);
                board.zobristKey ^= board.zobristSide;
                if (board.epSquare != NO_SQ)
                    board.zobristKey ^= board.zobristEP[board.epSquare % 8];
                board.epSquare   = NO_SQ;
                board.sideToMove = Color(board.sideToMove ^ 1);

                int nullScore = -alphaBeta(board, depth-1-R, -beta, -beta+1,
                                           ply+1, Move(), false);

                board.sideToMove = Color(board.sideToMove ^ 1);
                board.epSquare   = st.epSquare;
                board.zobristKey = st.zobrist;
                board.history.pop_back();

                if (stopSearch) return 0;
                if (nullScore >= beta) return beta;
            }
        }

        // IID: get a TT move via shallow search if PV node has none
        if (pvNode && ttMove.isNull() && depth >= 5) {
            alphaBeta(board, depth-2, alpha, beta, ply, prevMove, false);
            if (TTEntry* e = tt.probe(board.zobristKey)) ttMove = e->best;
        }

        // Generate & sort moves
        auto moves = board.generateMoves();
        if (moves.empty()) return inCheck ? -(MATE_SCORE - ply) : 0;

        std::sort(moves.begin(), moves.end(), [&](const Move& a, const Move& b){
            return scoreMove(a, ttMove, ply, prevMove) >
                   scoreMove(b, ttMove, ply, prevMove);
        });

        static const int futilityMargin[] = {0,100,200,300,400,500,600};
        bool futilityOk = !pvNode && !inCheck && depth <= 6
                          && abs(alpha) < MATE_SCORE - 200
                          && staticEval + futilityMargin[depth] <= alpha;

        Move bestMove;
        int origAlpha  = alpha;
        int legalCount = 0;

        for (int i = 0; i < (int)moves.size(); i++) {
            Move& m = moves[i];
            board.makeMove(m);
            if (board.isInCheck(Color(board.sideToMove ^ 1))) {
                board.unmakeMove(m); continue;
            }
            legalCount++;

            bool givesCheck = board.isInCheck(board.sideToMove);
            bool tactical   = m.isCapture() || m.isPromo() || givesCheck;

            // Futility pruning
            if (futilityOk && !tactical && legalCount > 1) {
                board.unmakeMove(m); continue;
            }

            int score;
            if (legalCount == 1) {
                score = -alphaBeta(board, depth-1, -beta, -alpha, ply+1, m);
            } else {
                // LMR
                int R = 0;
                if (!tactical && !inCheck && depth >= 3 && legalCount >= 4) {
                    R = 1 + (legalCount >= 8 ? 1 : 0) + (!pvNode && legalCount >= 16 ? 1 : 0);
                }
                score = -alphaBeta(board, depth-1-R, -alpha-1, -alpha, ply+1, m);
                if (score > alpha && R > 0)
                    score = -alphaBeta(board, depth-1, -alpha-1, -alpha, ply+1, m);
                if (score > alpha && score < beta)
                    score = -alphaBeta(board, depth-1, -beta, -alpha, ply+1, m);
            }

            board.unmakeMove(m);
            if (stopSearch) return 0;

            if (score >= beta) {
                if (!m.isCapture()) {
                    // Killer update
                    if (!(killers[ply][0] == m)) {
                        killers[ply][1] = killers[ply][0];
                        killers[ply][0] = m;
                    }
                    // History gravity
                    int& h = history[(int)board.sideToMove][m.from()][m.to()];
                    h = std::min(h + depth*depth, 16000);
                    // Counter-move
                    if (!prevMove.isNull())
                        counterMove[prevMove.from()][prevMove.to()] = m;
                }
                tt.store(board.zobristKey, beta, m, depth, TT_LOWER);
                return beta;
            }
            if (score > alpha) {
                alpha    = score;
                bestMove = m;
                if (rootNode) bestMoveRoot = m;
            }
        }

        if (legalCount == 0) return inCheck ? -(MATE_SCORE - ply) : 0;
        TTFlag flag = (alpha > origAlpha) ? TT_EXACT : TT_UPPER;
        tt.store(board.zobristKey, alpha, bestMove, depth, flag);
        return alpha;
    }

    // ─── Iterative Deepening ─────────────────────────────────────────────────
    Move iterativeDeepening(Board& board, int maxDepthLimit, double timeSecs = 5.0) {
        clearForNewSearch();
        startTime     = std::chrono::steady_clock::now();
        timeLimitSecs = timeSecs;
        bestMoveRoot  = Move();

        Move bestMove;
        int  bestScore = 0;

        for (int depth = 1; depth <= maxDepthLimit; depth++) {
            maxDepth = depth;
            int score;

            if (depth >= 5 && abs(bestScore) < MATE_SCORE - 500) {
                int delta = 50;
                int lo = bestScore - delta, hi = bestScore + delta;
                while (true) {
                    score = alphaBeta(board, depth, lo, hi, 0);
                    if (stopSearch) break;
                    if      (score <= lo) { lo -= delta; delta = delta * 3 / 2; }
                    else if (score >= hi) { hi += delta; delta = delta * 3 / 2; }
                    else break;
                }
            } else {
                score = alphaBeta(board, depth, -INF, INF, 0);
            }

            if (stopSearch && !bestMoveRoot.isNull()) break;
            bestScore = score;
            if (!bestMoveRoot.isNull()) bestMove = bestMoveRoot;

            double t    = elapsed();
            long long n = nodes + qNodes;
            // Sample first 1000 TT entries to estimate fill
            int filled = 0;
            int sample = std::min((int)tt.table.size(), 1000);
            for (int j = 0; j < sample; j++) filled += tt.table[j].valid ? 1 : 0;
            int hashfull = (filled * 1000) / sample;

            std::string scoreStr;
            if (abs(score) > MATE_SCORE - 200) {
                int mi = (MATE_SCORE - abs(score) + 1) / 2;
                scoreStr = "mate " + std::to_string(score > 0 ? mi : -mi);
            } else {
                scoreStr = "cp " + std::to_string(score);
            }

            std::cout << "info depth "  << depth
                      << " score "      << scoreStr
                      << " nodes "      << n
                      << " nps "        << (long long)(n / (t + 1e-9))
                      << " time "       << (long long)(t * 1000)
                      << " hashfull "   << hashfull
                      << " pv "         << bestMove.toUCI()
                      << "\n";
            std::cout.flush();

            if (t >= timeSecs * 0.5 && depth >= 4) break;
            if (abs(score) > MATE_SCORE - 200)     break;
        }
        return bestMove;
    }

private:
    int scoreMove(const Move& m, const Move& ttMove,
                  int ply, const Move& prev) const {
        if (!ttMove.isNull() && m == ttMove)                    return 2000000;
        if (m.isCapture()) {
            int g = mvvLva(m);
            return (g >= 0) ? 1000000 + g : 400000 + g;  // winning caps first
        }
        if (m.isPromo())                                         return 900000 + PIECE_VALUE[m.promo()];
        if (!killers[ply][0].isNull() && m == killers[ply][0])  return 800000;
        if (!killers[ply][1].isNull() && m == killers[ply][1])  return 700000;
        if (!prev.isNull() && counterMove[prev.from()][prev.to()] == m) return 600000;
        // History (sum both sides to reduce cache thrashing)
        return history[0][m.from()][m.to()] + history[1][m.from()][m.to()];
    }
};
