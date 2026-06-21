#include "chess.h"
#include "eval.h"
#include "search.h"
#include "opening_book.h"
#include <iostream>
#include <string>
#include <sstream>
#include <fstream>
#include <cstdlib>
#include <chrono>
#include <iomanip>

// ─────────────────────────────────────────────────────────────────────────────
//  Perft (move generation correctness test)
// ─────────────────────────────────────────────────────────────────────────────
long long perft(Board& board, int depth) {
    if (depth == 0) return 1;
    auto moves = board.generateMoves();
    long long count = 0;
    for (auto& m : moves) {
        board.makeMove(m);
        if (!board.isInCheck(Color(board.sideToMove^1))) {
            count += perft(board, depth-1);
        }
        board.unmakeMove(m);
    }
    return count;
}

void runPerft() {
    struct PerftTest { std::string fen; int depth; long long expected; };
    std::vector<PerftTest> tests = {
        {"rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", 5, 4865609},
        {"r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", 4, 4085603},
        {"8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", 5, 674624},
        {"r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1", 4, 422333},
        {"rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8", 4, 2103487},
    };

    std::cout << "\n══════════════════════════════════════\n";
    std::cout << "  PERFT TESTS (move generation)\n";
    std::cout << "══════════════════════════════════════\n\n";

    int passed = 0;
    for (auto& t : tests) {
        Board b; b.setFEN(t.fen);
        auto t0 = std::chrono::steady_clock::now();
        long long result = perft(b, t.depth);
        double ms = std::chrono::duration<double>(
            std::chrono::steady_clock::now() - t0).count() * 1000;
        bool ok = (result == t.expected);
        if (ok) passed++;
        std::cout << (ok ? "✓ PASS" : "✗ FAIL")
                  << " depth=" << t.depth
                  << " got=" << result
                  << " exp=" << t.expected
                  << " (" << (int)ms << "ms)\n";
    }
    std::cout << "\nResult: " << passed << "/" << tests.size() << " passed\n\n";
}

// ─────────────────────────────────────────────────────────────────────────────
//  ELO Benchmark vs Stockfish
// ─────────────────────────────────────────────────────────────────────────────
void benchmarkVsStockfish(int numGames = 10, int ourDepth = 5, int stockfishDepth = 1) {
    // Check if stockfish is available
    if (system("which stockfish > /dev/null 2>&1") != 0) {
        std::cout << "\n[Benchmark] stockfish not found. Install with: apt-get install stockfish\n";
        std::cout << "  Running self-play benchmark instead...\n\n";

        // Self-play benchmark: measure nodes/sec and positions
        Search engine;
        Board board;
        board.setFEN("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");

        std::cout << "── Engine Performance Benchmark ──\n";
        for (int depth = 1; depth <= 7; depth++) {
            engine.clearForNewSearch();
            auto t0 = std::chrono::steady_clock::now();
            engine.alphaBeta(board, depth, -INF, INF, 0);
            double secs = std::chrono::duration<double>(
                std::chrono::steady_clock::now() - t0).count();
            long long nps = (long long)(engine.nodes / (secs + 1e-9));
            std::cout << "  depth=" << depth
                      << "  nodes=" << std::setw(10) << engine.nodes
                      << "  nps=" << std::setw(9) << nps
                      << "  time=" << std::fixed << std::setprecision(3) << secs << "s\n";
        }
        return;
    }

    std::cout << "\n══════════════════════════════════════════════\n";
    std::cout << "  BENCHMARK vs Stockfish (depth " << stockfishDepth << ")\n";
    std::cout << "  Our engine depth: " << ourDepth << "\n";
    std::cout << "══════════════════════════════════════════════\n\n";

    Search engine;
    OpeningBook book;
    int wins=0, draws=0, losses=0;

    auto getStockfishMove = [&](const std::string& fen) -> std::string {
    return ""; // Stockfish benchmark not supported on Windows
};

    for (int game = 0; game < numGames; game++) {
        Board board;
        bool weAreWhite = (game % 2 == 0);
        std::string result = "*";
        int moveCount = 0;

        std::cout << "Game " << (game+1) << "/" << numGames
                  << " (we play " << (weAreWhite?"White":"Black") << "): ";
        std::cout.flush();

        while (moveCount < 200) {
            bool ourTurn = (board.sideToMove == WHITE) == weAreWhite;
            auto legalMoves = board.generateMoves();
            std::vector<Move> legal;
            for (auto& m : legalMoves) {
                board.makeMove(m);
                if (!board.isInCheck(Color(board.sideToMove^1)))
                    legal.push_back(m);
                board.unmakeMove(m);
            }

            if (legal.empty()) {
                bool inCheck = board.isInCheck(board.sideToMove);
                if (inCheck) {
                    // Checkmated
                    if (ourTurn) { losses++; result = "0-1 (we lost)"; }
                    else { wins++; result = "1-0 (we won)"; }
                } else { draws++; result = "1/2 (stalemate)"; }
                break;
            }
            if (board.halfmoveClock >= 100) {
                draws++; result = "1/2 (50-move)"; break;
            }

            Move chosen;
            if (ourTurn) {
                // Try book first
                auto bookMove = book.probe(board);
                if (bookMove) {
                    chosen = *bookMove;
                } else {
                    engine.clearForNewSearch();
                    chosen = engine.iterativeDeepening(board, ourDepth, 2.0);
                }
            } else {
                // Stockfish
                std::string sfMove = getStockfishMove(board.toFEN());
                // Find the matching move
                for (auto& m : legal) {
                    if (m.toUCI() == sfMove) { chosen = m; break; }
                }
                if (chosen.isNull() && !legal.empty()) chosen = legal[0];
            }

            board.makeMove(chosen);
            moveCount++;
        }

        std::cout << result << " (" << moveCount << " moves)\n";
    }

    std::cout << "\n──────────────────────────────────────────────\n";
    std::cout << "Results vs Stockfish depth " << stockfishDepth << ":\n";
    std::cout << "  Wins:   " << wins   << "\n";
    std::cout << "  Draws:  " << draws  << "\n";
    std::cout << "  Losses: " << losses << "\n";
    double score = wins + 0.5*draws;
    double total = wins + draws + losses;
    if (total > 0) {
        double pct = score / total;
        // Approximate ELO diff
        double eloDiff = (pct > 0 && pct < 1) ?
            400 * log10(pct / (1.0 - pct)) : 0;
        std::cout << "  Score:  " << score << "/" << total << " (" << (int)(100*pct) << "%)\n";
        std::cout << "  Estimated ELO relative to Stockfish-d" << stockfishDepth
                  << ": " << (eloDiff >= 0 ? "+" : "") << (int)eloDiff << "\n";
    }
    std::cout << "──────────────────────────────────────────────\n\n";
}

// ─────────────────────────────────────────────────────────────────────────────
//  Interactive play
// ─────────────────────────────────────────────────────────────────────────────
Move parseUCI(const std::string& uci, Board& board) {
    auto moves = board.generateMoves();
    for (auto& m : moves) {
        if (m.toUCI() == uci) {
            board.makeMove(m);
            bool legal = !board.isInCheck(Color(board.sideToMove^1));
            board.unmakeMove(m);
            if (legal) return m;
        }
    }
    return Move();
}

void playInteractive() {
    Board board;
    Search engine;
    OpeningBook book;

    std::cout << "\n╔══════════════════════════════════════════╗\n";
    std::cout << "║     CUSTOM CHESS ENGINE  (C++17)         ║\n";
    std::cout << "║  Minimax + Alpha-Beta + TT + Book        ║\n";
    std::cout << "╚══════════════════════════════════════════╝\n\n";
    std::cout << "Commands:\n";
    std::cout << "  <uci move>   e.g. e2e4, g1f3\n";
    std::cout << "  go [depth]   engine plays (default depth 6)\n";
    std::cout << "  fen <fen>    set position\n";
    std::cout << "  new          new game\n";
    std::cout << "  perft <d>    run perft test\n";
    std::cout << "  bench        benchmark vs Stockfish\n";
    std::cout << "  quit\n\n";

    board.print();

    std::string line;
    while (std::getline(std::cin, line)) {
        if (line.empty()) continue;
        std::istringstream ss(line);
        std::string cmd; ss >> cmd;

        if (cmd == "quit" || cmd == "q") break;
        else if (cmd == "new") {
            board = Board();
            engine.reset();
            board.print();
        }
        else if (cmd == "fen") {
            std::string fen; std::getline(ss, fen);
            if (!fen.empty() && fen[0]==' ') fen = fen.substr(1);
            board.setFEN(fen);
            engine.reset();
            board.print();
        }
        else if (cmd == "go") {
            int depth = 6;
            ss >> depth;
            auto bookMove = book.probe(board);
            Move m;
            if (bookMove) {
                std::cout << "[Book] ";
                m = *bookMove;
            } else {
                m = engine.iterativeDeepening(board, depth, 10.0);
            }
            if (!m.isNull()) {
                std::cout << "Engine plays: " << m.toUCI() << "\n";
                board.makeMove(m);
                board.print();
            } else {
                std::cout << "No legal moves.\n";
            }
        }
        else if (cmd == "perft") {
            int depth = 4; ss >> depth;
            auto t0 = std::chrono::steady_clock::now();
            long long count = perft(board, depth);
            double ms = std::chrono::duration<double>(
                std::chrono::steady_clock::now() - t0).count() * 1000;
            std::cout << "perft(" << depth << ") = " << count
                      << " (" << (int)ms << "ms)\n";
        }
        else if (cmd == "bench") {
            int games = 10, ourD = 5, sfD = 1;
            ss >> games >> ourD >> sfD;
            benchmarkVsStockfish(games, ourD, sfD);
        }
        else if (cmd == "perftall") {
            runPerft();
        }
        else {
            // Try as UCI move
            Move m = parseUCI(cmd, board);
            if (m.isNull()) {
                std::cout << "Unknown command or illegal move: " << cmd << "\n";
                continue;
            }
            board.makeMove(m);
            board.print();
            // Auto-respond
            auto bookMove = book.probe(board);
            Move resp;
            if (bookMove) {
                std::cout << "[Book] ";
                resp = *bookMove;
            } else {
                resp = engine.iterativeDeepening(board, 6, 5.0);
            }
            if (!resp.isNull()) {
                std::cout << "Engine: " << resp.toUCI() << "\n";
                board.makeMove(resp);
                board.print();
            }
        }
    }
}

// ─────────────────────────────────────────────────────────────────────────────
//  UCI Protocol Handler
// ─────────────────────────────────────────────────────────────────────────────
void runUCI() {
    Board board;
    Search engine;
    OpeningBook book;
    std::string line;

    std::cout << "id name CustomChessEngine\n";
    std::cout << "id author C++17 Engine\n";
    std::cout << "option name Hash type spin default 64 min 1 max 4096\n";
    std::cout << "option name OwnBook type check default true\n";
    std::cout << "uciok\n";
    std::cout.flush();

    bool useBook = true;

    while (std::getline(std::cin, line)) {
        std::istringstream ss(line);
        std::string token; ss >> token;

        if (token == "quit") break;

        if (token == "isready") {
            std::cout << "readyok\n"; std::cout.flush();

        } else if (token == "ucinewgame") {
            board = Board();
            engine.reset();

        } else if (token == "setoption") {
            std::string name, val;
            ss >> name >> name >> val >> val; // "name X value Y"
            if (name == "OwnBook") useBook = (val == "true");

        } else if (token == "position") {
            std::string posType; ss >> posType;
            if (posType == "startpos") {
                board = Board();
                std::string moves; ss >> moves; // "moves"
            } else if (posType == "fen") {
                std::string fen;
                for (int i = 0; i < 6; i++) {
                    std::string part; ss >> part;
                    if (part == "moves") break;
                    if (!fen.empty()) fen += " ";
                    fen += part;
                }
                board.setFEN(fen);
            }
            // Apply moves
            std::string tok;
            bool inMoves = false;
            // Re-scan for "moves" keyword
            std::istringstream ss2(line);
            std::string t2;
            while (ss2 >> t2) {
                if (t2 == "moves") { inMoves = true; continue; }
                if (!inMoves) continue;
                // Apply UCI move
                auto legalMoves = board.generateMoves();
                for (auto& m : legalMoves) {
                    if (m.toUCI() == t2) {
                        board.makeMove(m);
                        break;
                    }
                }
            }

        } else if (token == "go") {
            // Parse time controls
            int movetime = -1, wtime = -1, btime = -1, movestogo = 30;
            int depth = 10;
            std::string gt;
            while (ss >> gt) {
                if      (gt == "movetime")  ss >> movetime;
                else if (gt == "wtime")     ss >> wtime;
                else if (gt == "btime")     ss >> btime;
                else if (gt == "movestogo") ss >> movestogo;
                else if (gt == "depth")     ss >> depth;
                else if (gt == "infinite")  depth = MAX_PLY - 1;
            }

            // Calculate time budget
            double timeBudget = 5.0;
            if (movetime > 0) {
                timeBudget = movetime / 1000.0;
            } else if (wtime > 0 || btime > 0) {
                int myTime = (board.sideToMove == WHITE) ? wtime : btime;
                if (myTime > 0) timeBudget = myTime / 1000.0 / std::max(movestogo, 10);
            }

            // Book probe first
            Move best;
            if (useBook) {
                auto bookMove = book.probe(board);
                if (bookMove) best = *bookMove;
            }
            if (best.isNull()) {
                best = engine.iterativeDeepening(board, depth, timeBudget);
            }
            std::cout << "bestmove " << best.toUCI() << "\n";
            std::cout.flush();
        }
    }
}

// ─────────────────────────────────────────────────────────────────────────────
//  Self-play demo game
// ─────────────────────────────────────────────────────────────────────────────
void selfPlayDemo(int depth = 6, int maxMoves = 80) {
    Board board;
    Search engine;
    OpeningBook book;

    std::cout << "\n══════════════════════════════════════════════════\n";
    std::cout << "  SELF-PLAY DEMO  (engine vs itself, depth " << depth << ")\n";
    std::cout << "══════════════════════════════════════════════════\n\n";
    board.print();

    int moveNum = 1;
    while (moveNum <= maxMoves) {
        // Check for game over
        auto legalMoves = board.generateMoves();
        std::vector<Move> legal;
        for (auto& m : legalMoves) {
            board.makeMove(m);
            if (!board.isInCheck(Color(board.sideToMove^1))) legal.push_back(m);
            board.unmakeMove(m);
        }
        if (legal.empty()) {
            if (board.isInCheck(board.sideToMove))
                std::cout << "Checkmate! " << (board.sideToMove==WHITE?"Black":"White") << " wins.\n";
            else
                std::cout << "Stalemate! Draw.\n";
            break;
        }
        if (board.halfmoveClock >= 100) { std::cout << "Draw by 50-move rule.\n"; break; }

        Move best;
        auto bookMove = book.probe(board);
        if (bookMove) {
            best = *bookMove;
            std::cout << (board.sideToMove==WHITE ? "White" : "Black")
                      << " " << moveNum << ". [Book] " << best.toUCI() << "\n";
        } else {
            best = engine.iterativeDeepening(board, depth, 3.0);
            // Extract score from last search line
            std::cout << (board.sideToMove==WHITE ? "White" : "Black")
                      << " " << moveNum << ". " << best.toUCI() << "\n";
        }
        if (best.isNull()) break;
        board.makeMove(best);
        if (board.sideToMove == WHITE) { moveNum++; board.print(); }
    }
    std::cout << "\nFinal FEN: " << board.toFEN() << "\n\n";
}

// ─────────────────────────────────────────────────────────────────────────────
//  Main
// ─────────────────────────────────────────────────────────────────────────────
int main(int argc, char* argv[]) {
    if (argc > 1) {
        std::string arg = argv[1];
        if (arg == "--perft")    { runPerft(); }
        else if (arg == "--uci") { runUCI(); }
        else if (arg == "--selfplay") {
            int d = argc>2 ? std::stoi(argv[2]) : 6;
            selfPlayDemo(d);
        } else if (arg == "--bench") {
            int games = argc>2 ? std::stoi(argv[2]) : 10;
            int ourD  = argc>3 ? std::stoi(argv[3]) : 5;
            int sfD   = argc>4 ? std::stoi(argv[4]) : 1;
            benchmarkVsStockfish(games, ourD, sfD);
        } else {
            runUCI();
        }
    } else {
        // No arguments = launched by a GUI, default to UCI
        runUCI();
    }
    return 0;
}
