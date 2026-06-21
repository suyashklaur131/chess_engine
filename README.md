# Chess Engine — C++17

A complete, tournament-legal chess engine verified against 5 standard perft suites.
Implements minimax with alpha-beta pruning, iterative deepening, transposition table,
opening book, and UCI protocol — all from scratch using bitboards.

---

## Build

```bash
make          # release (-O3 -march=native)
make debug    # ASan + UBSan
```

Requires g++ ≥ 9 with C++17.

---

## Usage

### Interactive shell
```
./chess_engine
```

| Command | Effect |
|---|---|
| `e2e4` | You play a move; engine auto-responds |
| `go [depth]` | Engine plays current position (default depth 6) |
| `fen <fen>` | Set position from FEN |
| `new` | Reset to start |
| `perft <d>` | Count nodes to depth d |
| `perftall` | Run all 5 perft test suites |
| `bench` | Node-rate benchmark (or vs Stockfish if installed) |
| `quit` | Exit |

### UCI protocol (connect to any chess GUI)
```
./chess_engine --uci
```
Supports `position`, `go movetime/depth/wtime/btime`, `setoption`, `ucinewgame`.

### Self-play demo
```
./chess_engine --selfplay [depth]
```

### Stockfish ELO benchmark
```
./chess_engine --bench [games] [our_depth] [sf_depth]
# e.g.:  ./chess_engine --bench 20 6 1
```

---

## Architecture

```
src/
  chess.h          Types, 32-bit Move encoding, Board declaration, TT structs
  board.cpp        Bitboard move generation, make/unmake, FEN, Zobrist hashing
  eval.h           Material + piece-square tables, endgame king PSTs, MVV-LVA
  search.h         Search engine (see below)
  opening_book.h   35 mainlines / 122 positions
  main.cpp         Interactive shell, UCI, perft, benchmark, self-play
```

---

## Search Features

| Technique | Detail |
|---|---|
| **Iterative deepening** | Depth 1 → N with time management |
| **Aspiration windows** | ±50cp window from depth 5, widens on fail |
| **Alpha-beta** | Full PVS (principal variation search) |
| **Transposition table** | 4M entries, depth-preferred + always-replace |
| **Null-move pruning** | R = 3 + depth/6, skipped in endgame/check |
| **Late move reduction** | R = 1–3 based on move index and node type |
| **Futility pruning** | Margins 100–600cp at depths 1–6 |
| **Razoring** | At depth 1, drop into qsearch if eval + 300 < alpha |
| **IID** | Internal iterative deepening on PV nodes without TT move |
| **Quiescence** | Captures + promotions, delta pruning |
| **Move ordering** | TT → winning caps (MVV-LVA) → promos → killers × 2 → counter-move → history |
| **Check extension** | +1 ply when in check |
| **Killer moves** | 2 per ply |
| **History heuristic** | Indexed by [color][from][to], capped at 16000 |
| **Counter-move table** | Best reply indexed by previous move |

---

## Evaluation

- Material: P=100, N=320, B=330, R=500, Q=900
- Piece-square tables for all 6 piece types
- Separate middlegame / endgame king tables
- Bishop pair +30cp bonus

---

## Bitboard Implementation

### Move generation
- **Pawns**: Pre-computed attack tables `PAWN_ATTACKS[2][64]`
- **Knights / Kings**: Pre-computed `KNIGHT_ATTACKS[64]`, `KING_ATTACKS[64]`
- **Bishops / Queens (diagonals)**: Hyperbola quintessence
- **Rooks / Queens (files)**: Hyperbola quintessence
- **Rooks / Queens (ranks)**: 8×256 lookup table (hyperbola quintessence is *unsafe* for ranks — adjacent bits cause subtraction carry across byte boundaries)

The rank-attack lookup was the critical bug discovered during development:
`o^(o-2s)` via `__builtin_bswap64` only works when piece bits are ≥8 positions apart.
On ranks all 8 bits are in the same byte, so the byte-swap mirror is a no-op.

### Zobrist hashing
- 64-bit keys: `piece × color × square` (2×6×64 = 768 values)
- Side to move, castling rights (16 values), en-passant file (8 values)
- Null-move pruning correctly flips `zobristSide` and removes the ep key

---

## Verified Perft Results

```
✓ Starting position     depth 5   4,865,609   (342ms)
✓ Kiwipete              depth 4   4,085,603   (316ms)
✓ EP + stalemate        depth 5     674,624    (46ms)
✓ Mirror position       depth 4     422,333    (27ms)
✓ Promotion + castle    depth 4   2,103,487   (153ms)
```

## Tactical Test Results

```
Scholar's mate (1 move)     Qxf7#    ✓  finds immediately
Forced mate in 2            Qg6!!    ✓  depth 6 / 39ms
Back-rank mate              Rd8+     ✓  depth 1
Knight fork                 Nf6+     ✓  (fork on king+rook)
```

---

## Connecting to a GUI

To use with Arena, Cute Chess, or any UCI-compatible GUI:

1. Build the engine: `make`
2. In the GUI, add a new engine pointing to `./chess_engine --uci`
3. Set hash size, book on/off via UCI options

