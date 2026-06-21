#include "chess.h"
#include <cassert>
#include <cstring>
#include <random>
#include <algorithm>
#include <cctype>

// ─────────────────────────────────────────────────────────────────────────────
//  Bitboard helpers
// ─────────────────────────────────────────────────────────────────────────────
static inline int lsb(Bitboard b) { return __builtin_ctzll(b); }
static inline int popcount(Bitboard b) { return __builtin_popcountll(b); }
static inline Bitboard popLSB(Bitboard& b) { Bitboard t = b & -b; b &= b-1; return t; }

static const Bitboard FILE_A = 0x0101010101010101ULL;
static const Bitboard FILE_H = 0x8080808080808080ULL;
static const Bitboard RANK_1 = 0x00000000000000FFULL;
static const Bitboard RANK_8 = 0xFF00000000000000ULL;

// Pre-computed attack tables
static Bitboard KNIGHT_ATTACKS[64];
static Bitboard KING_ATTACKS[64];
static Bitboard PAWN_ATTACKS[2][64];

// Rank attack lookup [file 0-7][rank occupancy byte 0-255]
static uint8_t rankAttackTable[8][256];

static void initRankAttacks() {
    for (int file = 0; file < 8; file++) {
        for (int occ = 0; occ < 256; occ++) {
            uint8_t atk = 0;
            for (int f = file+1; f < 8; f++) { atk |= (1<<f); if (occ & (1<<f)) break; }
            for (int f = file-1; f >= 0; f--) { atk |= (1<<f); if (occ & (1<<f)) break; }
            rankAttackTable[file][occ] = atk;
        }
    }
}

static Bitboard rankAttacks(int sq, Bitboard occ) {
    int r = sq / 8, f = sq % 8;
    uint8_t rankOcc = (uint8_t)((occ >> (r * 8)) & 0xFF);
    return (Bitboard)rankAttackTable[f][rankOcc] << (r * 8);
}

static void initAttackTables() {
    static bool inited = false;
    if (inited) return;
    inited = true;

    for (int sq = 0; sq < 64; sq++) {
        int r = sq / 8, f = sq % 8;
        Bitboard b = 1ULL << sq;

        // Knight
        Bitboard kn = 0;
        if (r>1 && f>0) kn |= b >> 17;
        if (r>1 && f<7) kn |= b >> 15;
        if (r>0 && f>1) kn |= b >> 10;
        if (r>0 && f<6) kn |= b >> 6;
        if (r<7 && f>1) kn |= b << 6;
        if (r<7 && f<6) kn |= b << 10;
        if (r<6 && f>0) kn |= b << 15;
        if (r<6 && f<7) kn |= b << 17;
        KNIGHT_ATTACKS[sq] = kn;

        // King
        Bitboard kg = 0;
        if (f>0) kg |= b >> 1;
        if (f<7) kg |= b << 1;
        if (r>0) kg |= b >> 8;
        if (r<7) kg |= b << 8;
        if (r>0 && f>0) kg |= b >> 9;
        if (r>0 && f<7) kg |= b >> 7;
        if (r<7 && f>0) kg |= b << 7;
        if (r<7 && f<7) kg |= b << 9;
        KING_ATTACKS[sq] = kg;

        // Pawn attacks
        PAWN_ATTACKS[WHITE][sq] = 0;
        PAWN_ATTACKS[BLACK][sq] = 0;
        if (r<7) {
            if (f>0) PAWN_ATTACKS[WHITE][sq] |= b << 7;
            if (f<7) PAWN_ATTACKS[WHITE][sq] |= b << 9;
        }
        if (r>0) {
            if (f>0) PAWN_ATTACKS[BLACK][sq] |= b >> 9;
            if (f<7) PAWN_ATTACKS[BLACK][sq] |= b >> 7;
        }
    }
    initRankAttacks();
}

// Hyperbola quintessence — works for files and diagonals (bits spaced >= 8 apart).
// NOT safe for ranks (adjacent bits can borrow across byte boundaries on subtraction).
static Bitboard slidingAttacks(int sq, Bitboard occ, Bitboard mask) {
    Bitboard forward = occ & mask;
    Bitboard reverse = __builtin_bswap64(forward);
    Bitboard sqBit = 1ULL << sq;
    Bitboard sqRev = __builtin_bswap64(sqBit);
    forward = (forward - 2*sqBit);
    reverse = (reverse - 2*sqRev);
    forward ^= __builtin_bswap64(reverse);
    return forward & mask;
}

static Bitboard rookAttacksSlow(int sq, Bitboard occ) {
    int f = sq % 8;
    Bitboard fileMask = FILE_A << f;
    return rankAttacks(sq, occ)
         | slidingAttacks(sq, occ, fileMask & ~(1ULL<<sq));
}

static Bitboard bishopAttacksSlow(int sq, Bitboard occ) {
    int r = sq/8, f = sq%8;
    Bitboard diag1 = 0, diag2 = 0;
    for (int i = 1; i < 8; i++) {
        if (r+i<8 && f+i<8) diag1 |= 1ULL<<((r+i)*8+(f+i));
        if (r-i>=0 && f-i>=0) diag1 |= 1ULL<<((r-i)*8+(f-i));
        if (r+i<8 && f-i>=0) diag2 |= 1ULL<<((r+i)*8+(f-i));
        if (r-i>=0 && f+i<8) diag2 |= 1ULL<<((r-i)*8+(f+i));
    }
    return slidingAttacks(sq, occ, diag1) | slidingAttacks(sq, occ, diag2);
}

// ─────────────────────────────────────────────────────────────────────────────
//  Move UCI string
// ─────────────────────────────────────────────────────────────────────────────
std::string Move::toUCI() const {
    if (isNull()) return "0000";
    auto sq2str = [](int sq) -> std::string {
        return std::string(1,'a'+sq%8) + std::string(1,'1'+sq/8);
    };
    std::string s = sq2str(from()) + sq2str(to());
    if (isPromo()) {
        const char promoChars[] = "pnbrqk";
        s += promoChars[promo()];
    }
    return s;
}

// ─────────────────────────────────────────────────────────────────────────────
//  Board constructor
// ─────────────────────────────────────────────────────────────────────────────
Board::Board() {
    initAttackTables();
    std::fill(mailbox, mailbox+64, NONE_PIECE);
    std::fill(mailboxColor, mailboxColor+64, WHITE);
    initZobrist();
    setFEN("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
}

void Board::initZobrist() {
    std::mt19937_64 rng(0xDEADBEEFCAFEBABEULL);
    for (int c = 0; c < 2; c++)
        for (int p = 0; p < 6; p++)
            for (int sq = 0; sq < 64; sq++)
                zobristPiece[c][p][sq] = rng();
    zobristSide = rng();
    for (int i = 0; i < 16; i++) zobristCastle[i] = rng();
    for (int i = 0; i < 8;  i++) zobristEP[i] = rng();
}

void Board::updateZobrist(int sq, Color c, PieceType pt, bool add) {
    (void)add;
    zobristKey ^= zobristPiece[c][pt][sq];
}

void Board::placePiece(int sq, Color c, PieceType pt) {
    Bitboard bit = 1ULL << sq;
    pieces[c][pt] |= bit;
    occupied[c]   |= bit;
    allOccupied   |= bit;
    mailbox[sq]    = pt;
    mailboxColor[sq] = c;
    zobristKey ^= zobristPiece[c][pt][sq];
}

void Board::removePiece(int sq) {
    int pt = mailbox[sq];
    Color c = mailboxColor[sq];
    Bitboard bit = 1ULL << sq;
    pieces[c][pt] &= ~bit;
    occupied[c]   &= ~bit;
    allOccupied   &= ~bit;
    mailbox[sq] = NONE_PIECE;
    zobristKey ^= zobristPiece[c][pt][sq];
}

// ─────────────────────────────────────────────────────────────────────────────
//  FEN parsing
// ─────────────────────────────────────────────────────────────────────────────
void Board::setFEN(const std::string& fen) {
    for (auto& bb : pieces) std::fill(bb, bb+6, 0ULL);
    std::fill(occupied, occupied+2, 0ULL);
    allOccupied = 0;
    std::fill(mailbox, mailbox+64, NONE_PIECE);
    zobristKey = 0;
    history.clear();

    std::istringstream ss(fen);
    std::string board, side, castle, ep;
    ss >> board >> side >> castle >> ep;
    ss >> halfmoveClock >> fullmoveNumber;

    // Board
    int sq = 56; // a8
    for (char c : board) {
        if (c == '/') { sq -= 16; }
        else if (isdigit(c)) { sq += c-'0'; }
        else {
            Color col = isupper(c) ? WHITE : BLACK;
            std::string pieces_str = "pnbrqk";
            int pt = pieces_str.find(tolower(c));
            placePiece(sq, col, (PieceType)pt);
            sq++;
        }
    }

    sideToMove = (side == "w") ? WHITE : BLACK;
    if (sideToMove == BLACK) zobristKey ^= zobristSide;

    castleRights = 0;
    if (castle.find('K') != std::string::npos) castleRights |= CASTLE_WK;
    if (castle.find('Q') != std::string::npos) castleRights |= CASTLE_WQ;
    if (castle.find('k') != std::string::npos) castleRights |= CASTLE_BK;
    if (castle.find('q') != std::string::npos) castleRights |= CASTLE_BQ;
    zobristKey ^= zobristCastle[castleRights];

    epSquare = NO_SQ;
    if (ep != "-") {
        epSquare = (ep[0]-'a') + (ep[1]-'1')*8;
        zobristKey ^= zobristEP[epSquare % 8];
    }
}

std::string Board::toFEN() const {
    std::string fen;
    for (int r = 7; r >= 0; r--) {
        int empty = 0;
        for (int f = 0; f < 8; f++) {
            int sq = r*8+f;
            if (mailbox[sq] == NONE_PIECE) { empty++; }
            else {
                if (empty) { fen += ('0'+empty); empty=0; }
                const char wPieces[] = "PNBRQK";
                const char bPieces[] = "pnbrqk";
                fen += (mailboxColor[sq]==WHITE ? wPieces : bPieces)[mailbox[sq]];
            }
        }
        if (empty) fen += ('0'+empty);
        if (r>0) fen += '/';
    }
    fen += (sideToMove==WHITE) ? " w " : " b ";
    std::string cr;
    if (castleRights & CASTLE_WK) cr += 'K';
    if (castleRights & CASTLE_WQ) cr += 'Q';
    if (castleRights & CASTLE_BK) cr += 'k';
    if (castleRights & CASTLE_BQ) cr += 'q';
    if (cr.empty()) cr = "-";
    fen += cr + " ";
    if (epSquare == NO_SQ) fen += "-";
    else fen += std::string(1,'a'+epSquare%8) + std::string(1,'1'+epSquare/8);
    fen += " " + std::to_string(halfmoveClock) + " " + std::to_string(fullmoveNumber);
    return fen;
}

void Board::print() const {
    std::cout << "\n  +---+---+---+---+---+---+---+---+\n";
    for (int r = 7; r >= 0; r--) {
        std::cout << (r+1) << " |";
        for (int f = 0; f < 8; f++) {
            int sq = r*8+f;
            if (mailbox[sq] == NONE_PIECE) std::cout << " . |";
            else {
                const char wP[] = "PNBRQK";
                const char bP[] = "pnbrqk";
                char c = (mailboxColor[sq]==WHITE ? wP : bP)[mailbox[sq]];
                std::cout << " " << c << " |";
            }
        }
        std::cout << "\n  +---+---+---+---+---+---+---+---+\n";
    }
    std::cout << "    a   b   c   d   e   f   g   h\n";
    std::cout << "Side: " << (sideToMove==WHITE?"White":"Black")
              << "  FEN: " << toFEN() << "\n\n";
}

// ─────────────────────────────────────────────────────────────────────────────
//  Attack generation
// ─────────────────────────────────────────────────────────────────────────────
Bitboard Board::pawnAttacks(int sq, Color c) const { return PAWN_ATTACKS[c][sq]; }
Bitboard Board::knightAttacks(int sq) const { return KNIGHT_ATTACKS[sq]; }
Bitboard Board::kingAttacks(int sq) const { return KING_ATTACKS[sq]; }
Bitboard Board::bishopAttacks(int sq, Bitboard occ) const { return bishopAttacksSlow(sq, occ); }
Bitboard Board::rookAttacks(int sq, Bitboard occ) const { return rookAttacksSlow(sq, occ); }
Bitboard Board::queenAttacks(int sq, Bitboard occ) const {
    return bishopAttacksSlow(sq, occ) | rookAttacksSlow(sq, occ);
}

bool Board::isSquareAttacked(int sq, Color by) const {
    if (PAWN_ATTACKS[by^1][sq] & pieces[by][PAWN]) return true;
    if (KNIGHT_ATTACKS[sq] & pieces[by][KNIGHT]) return true;
    if (KING_ATTACKS[sq] & pieces[by][KING]) return true;
    Bitboard diagAttacks = bishopAttacksSlow(sq, allOccupied);
    if (diagAttacks & (pieces[by][BISHOP] | pieces[by][QUEEN])) return true;
    Bitboard straightAttacks = rookAttacksSlow(sq, allOccupied);
    if (straightAttacks & (pieces[by][ROOK] | pieces[by][QUEEN])) return true;
    return false;
}

bool Board::isInCheck(Color c) const {
    int kingSq = lsb(pieces[c][KING]);
    return isSquareAttacked(kingSq, Color(c^1));
}

// ─────────────────────────────────────────────────────────────────────────────
//  Move generation
// ─────────────────────────────────────────────────────────────────────────────
void addMoves(std::vector<Move>& moves, int from, Bitboard targets,
              int piece, const Board& board, bool capturesOnly = false) {
    while (targets) {
        int to = lsb(targets); targets &= targets-1;
        int cap = board.mailbox[to];
        if (capturesOnly && cap == NONE_PIECE && to != board.epSquare) continue;
        moves.emplace_back(from, to, piece, cap);
    }
}

std::vector<Move> Board::generateMoves() const {
    std::vector<Move> moves;
    moves.reserve(64);
    Color us = sideToMove, them = Color(us^1);

    // Pawns
    Bitboard pawns = pieces[us][PAWN];
    while (pawns) {
        int sq = lsb(pawns); pawns &= pawns-1;
        // Captures
        Bitboard atk = PAWN_ATTACKS[us][sq] & occupied[them];
        while (atk) {
            int to = lsb(atk); atk &= atk-1;
            int cap = mailbox[to];
            int toRank = to/8;
            if (toRank == 0 || toRank == 7) {
                for (int p = KNIGHT; p <= QUEEN; p++)
                    moves.emplace_back(sq, to, PAWN, cap, p, false, false);
            } else {
                moves.emplace_back(sq, to, PAWN, cap);
            }
        }
        // En passant
        if (epSquare != NO_SQ && (PAWN_ATTACKS[us][sq] & (1ULL<<epSquare))) {
            moves.emplace_back(sq, epSquare, PAWN, PAWN, NONE_PIECE, true, false);
        }
        // Pushes
        int push = us==WHITE ? sq+8 : sq-8;
        if (push>=0 && push<64 && mailbox[push]==NONE_PIECE) {
            int toRank = push/8;
            if (toRank==0 || toRank==7) {
                for (int p = KNIGHT; p <= QUEEN; p++)
                    moves.emplace_back(sq, push, PAWN, NONE_PIECE, p);
            } else {
                moves.emplace_back(sq, push, PAWN);
                // Double push
                int startRank = us==WHITE ? 1 : 6;
                if (sq/8 == startRank) {
                    int dp = us==WHITE ? sq+16 : sq-16;
                    if (mailbox[dp]==NONE_PIECE)
                        moves.emplace_back(sq, dp, PAWN);
                }
            }
        }
    }

    // Knights
    Bitboard knights = pieces[us][KNIGHT];
    while (knights) {
        int sq = lsb(knights); knights &= knights-1;
        Bitboard targets = KNIGHT_ATTACKS[sq] & ~occupied[us];
        addMoves(moves, sq, targets, KNIGHT, *this);
    }

    // Bishops
    Bitboard bishops = pieces[us][BISHOP];
    while (bishops) {
        int sq = lsb(bishops); bishops &= bishops-1;
        Bitboard targets = bishopAttacksSlow(sq, allOccupied) & ~occupied[us];
        addMoves(moves, sq, targets, BISHOP, *this);
    }

    // Rooks
    Bitboard rooks = pieces[us][ROOK];
    while (rooks) {
        int sq = lsb(rooks); rooks &= rooks-1;
        Bitboard targets = rookAttacksSlow(sq, allOccupied) & ~occupied[us];
        addMoves(moves, sq, targets, ROOK, *this);
    }

    // Queens
    Bitboard queens = pieces[us][QUEEN];
    while (queens) {
        int sq = lsb(queens); queens &= queens-1;
        Bitboard targets = (bishopAttacksSlow(sq, allOccupied) |
                            rookAttacksSlow(sq, allOccupied)) & ~occupied[us];
        addMoves(moves, sq, targets, QUEEN, *this);
    }

    // King
    {
        int sq = lsb(pieces[us][KING]);
        Bitboard targets = KING_ATTACKS[sq] & ~occupied[us];
        addMoves(moves, sq, targets, KING, *this);

        // Castling
        if (us == WHITE) {
            if ((castleRights & CASTLE_WK) &&
                !(allOccupied & 0x60ULL) &&
                !isSquareAttacked(E1, BLACK) &&
                !isSquareAttacked(F1, BLACK) &&
                !isSquareAttacked(G1, BLACK))
                moves.emplace_back(E1, G1, KING, NONE_PIECE, NONE_PIECE, false, true);
            if ((castleRights & CASTLE_WQ) &&
                !(allOccupied & 0xEULL) &&
                !isSquareAttacked(E1, BLACK) &&
                !isSquareAttacked(D1, BLACK) &&
                !isSquareAttacked(C1, BLACK))
                moves.emplace_back(E1, C1, KING, NONE_PIECE, NONE_PIECE, false, true);
        } else {
            if ((castleRights & CASTLE_BK) &&
                !(allOccupied & 0x6000000000000000ULL) &&
                !isSquareAttacked(E8, WHITE) &&
                !isSquareAttacked(F8, WHITE) &&
                !isSquareAttacked(G8, WHITE))
                moves.emplace_back(E8, G8, KING, NONE_PIECE, NONE_PIECE, false, true);
            if ((castleRights & CASTLE_BQ) &&
                !(allOccupied & 0x0E00000000000000ULL) &&
                !isSquareAttacked(E8, WHITE) &&
                !isSquareAttacked(D8, WHITE) &&
                !isSquareAttacked(C8, WHITE))
                moves.emplace_back(E8, C8, KING, NONE_PIECE, NONE_PIECE, false, true);
        }
    }

    return moves;
}

std::vector<Move> Board::generateCaptures() const {
    std::vector<Move> moves;
    moves.reserve(32);
    Color us = sideToMove, them = Color(us^1);

    Bitboard pawns = pieces[us][PAWN];
    while (pawns) {
        int sq = lsb(pawns); pawns &= pawns-1;
        Bitboard atk = PAWN_ATTACKS[us][sq] & occupied[them];
        while (atk) {
            int to = lsb(atk); atk &= atk-1;
            int cap = mailbox[to];
            int toRank = to/8;
            if (toRank==0||toRank==7) {
                for (int p = KNIGHT; p<=QUEEN; p++)
                    moves.emplace_back(sq,to,PAWN,cap,p);
            } else moves.emplace_back(sq,to,PAWN,cap);
        }
        if (epSquare!=NO_SQ && (PAWN_ATTACKS[us][sq]&(1ULL<<epSquare)))
            moves.emplace_back(sq,epSquare,PAWN,PAWN,NONE_PIECE,true);
    }
    auto addCaps = [&](int sq, Bitboard targets, int pt) {
        targets &= occupied[them];
        while (targets) {
            int to = lsb(targets); targets &= targets-1;
            moves.emplace_back(sq,to,pt,mailbox[to]);
        }
    };
    Bitboard b;
    b = pieces[us][KNIGHT]; while(b){int sq=lsb(b);b&=b-1; addCaps(sq,KNIGHT_ATTACKS[sq],KNIGHT);}
    b = pieces[us][BISHOP]; while(b){int sq=lsb(b);b&=b-1; addCaps(sq,bishopAttacksSlow(sq,allOccupied),BISHOP);}
    b = pieces[us][ROOK];   while(b){int sq=lsb(b);b&=b-1; addCaps(sq,rookAttacksSlow(sq,allOccupied),ROOK);}
    b = pieces[us][QUEEN];  while(b){int sq=lsb(b);b&=b-1; addCaps(sq,(bishopAttacksSlow(sq,allOccupied)|rookAttacksSlow(sq,allOccupied)),QUEEN);}
    int kSq = lsb(pieces[us][KING]); addCaps(kSq, KING_ATTACKS[kSq], KING);
    return moves;
}

bool Board::isLegalMove(Move m) const {
    Board copy = *this;
    copy.makeMove(m);
    return !copy.isInCheck(sideToMove);
}

// ─────────────────────────────────────────────────────────────────────────────
//  Make / Unmake
// ─────────────────────────────────────────────────────────────────────────────
static const int castleRightsMask[64] = {
    13,15,15,15,12,15,15,14,
    15,15,15,15,15,15,15,15,
    15,15,15,15,15,15,15,15,
    15,15,15,15,15,15,15,15,
    15,15,15,15,15,15,15,15,
    15,15,15,15,15,15,15,15,
    15,15,15,15,15,15,15,15,
     7,15,15,15, 3,15,15,11
};

void Board::makeMove(Move m) {
    BoardState state;
    state.castleRights = castleRights;
    state.epSquare = epSquare;
    state.halfmoveClock = halfmoveClock;
    state.capturedPiece = m.captured();
    state.zobrist = zobristKey;
    history.push_back(state);

    // Update zobrist for old state
    zobristKey ^= zobristCastle[castleRights];
    if (epSquare != NO_SQ) zobristKey ^= zobristEP[epSquare % 8];

    int from = m.from(), to = m.to();
    int piece = m.piece();
    Color us = sideToMove, them = Color(us^1);

    halfmoveClock++;
    if (piece == PAWN || m.isCapture()) halfmoveClock = 0;
    if (us == BLACK) fullmoveNumber++;

    epSquare = NO_SQ;

    // Capture
    if (m.captured() != NONE_PIECE && !m.isEP()) {
        removePiece(to);
    }

    // Move piece
    removePiece(from);
    placePiece(to, us, (PieceType)(m.isPromo() ? m.promo() : piece));

    // En passant capture
    if (m.isEP()) {
        int capSq = us==WHITE ? to-8 : to+8;
        removePiece(capSq);
    }

    // Double pawn push
    if (piece==PAWN && abs(to-from)==16) {
        epSquare = us==WHITE ? from+8 : from-8;
        zobristKey ^= zobristEP[epSquare % 8];
    }

    // Castling rook
    if (m.isCastle()) {
        if (to==G1) { removePiece(H1); placePiece(F1, WHITE, ROOK); }
        else if (to==C1) { removePiece(A1); placePiece(D1, WHITE, ROOK); }
        else if (to==G8) { removePiece(H8); placePiece(F8, BLACK, ROOK); }
        else if (to==C8) { removePiece(A8); placePiece(D8, BLACK, ROOK); }
    }

    castleRights &= castleRightsMask[from] & castleRightsMask[to];
    zobristKey ^= zobristCastle[castleRights];
    zobristKey ^= zobristSide;
    sideToMove = them;
}

void Board::unmakeMove(Move m) {
    BoardState& state = history.back();
    Color them = sideToMove, us = Color(them^1);
    sideToMove = us;

    int from = m.from(), to = m.to();
    int piece = m.piece();

    // Restore piece
    removePiece(to);
    placePiece(from, us, (PieceType)piece);

    // Restore capture
    if (m.captured() != NONE_PIECE && !m.isEP()) {
        placePiece(to, them, (PieceType)m.captured());
    }

    // En passant
    if (m.isEP()) {
        int capSq = us==WHITE ? to-8 : to+8;
        placePiece(capSq, them, PAWN);
    }

    // Castling
    if (m.isCastle()) {
        if (to==G1) { removePiece(F1); placePiece(H1, WHITE, ROOK); }
        else if (to==C1) { removePiece(D1); placePiece(A1, WHITE, ROOK); }
        else if (to==G8) { removePiece(F8); placePiece(H8, BLACK, ROOK); }
        else if (to==C8) { removePiece(D8); placePiece(A8, BLACK, ROOK); }
    }

    castleRights = state.castleRights;
    epSquare = state.epSquare;
    halfmoveClock = state.halfmoveClock;
    zobristKey = state.zobrist;
    if (us == BLACK) fullmoveNumber--;

    history.pop_back();
}
