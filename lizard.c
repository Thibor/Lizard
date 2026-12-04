#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <windows.h>

#define FALSE 0
#define TRUE 1
#define NAME "Lizard"
#define VERSION "2026-10-02"
#define START_FEN "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"
#define BIT(square) (1ULL << (square))
#define GET_TIME() ( (clock() * 1000) / CLOCKS_PER_SEC)
#define LSB(bitboard) _tzcnt_u64(bitboard)
#define COUNT(bitboard) _mm_popcnt_u64(bitboard)
#define FLIP_SQ(sq) ((sq)^0x38)
#define FLIP_BB(bitboard) _byteswap_uint64(bitboard)
#define FROM(move) ((move) & 63)
#define TO(move) (((move) >> 6) & 63)
#define PROMO(move) (((move) >> 12) & 7)
#define MK(from_sq, to_sq, promotion) ((Move)((from_sq) | ((to_sq) << 6) | ((promotion) << 12)))
#define INF 30000
#define MATE 29000
#define MAX_PLY 100
#define RANK_1_BB 0x00000000000000FFULL
#define RANK_2_BB 0x000000000000FF00ULL
#define RANK_3_BB 0x0000000000FF0000ULL
#define RANK_4_BB 0x00000000FF000000ULL
#define RANK_5_BB 0x000000FF00000000ULL
#define RANK_6_BB 0x0000FF0000000000ULL
#define RANK_7_BB 0x00FF000000000000ULL
#define RANK_8_BB 0xFF00000000000000ULL
#define FILE_A_BB 0x0101010101010101ULL
#define FILE_B_BB 0x0202020202020202ULL
#define FILE_C_BB 0x0404040404040404ULL
#define FILE_D_BB 0x0808080808080808ULL
#define FILE_E_BB 0x1010101010101010ULL
#define FILE_F_BB 0x2020202020202020ULL
#define FILE_G_BB 0x4040404040404040ULL
#define FILE_H_BB 0x8080808080808080ULL
#define PUT(color, pt, square) (pos->pieces[pt] |= BIT(square), pos->occupancy[color] |= BIT(square), pos->squares[square] = pt, pos->hash ^= ZOBRIST_PIECE[color][pt][square])
#define DEL(color, pt, square) (pos->pieces[pt] &= ~BIT(square), pos->occupancy[color] &= ~BIT(square), pos->squares[square] = EMPTY, pos->hash ^= ZOBRIST_PIECE[color][pt][square])

enum Color { WHITE, BLACK, COLOR_NB };
enum PieceType { PAWN, KNIGHT, BISHOP, ROOK, QUEEN, KING, PT_NB, EMPTY = PT_NB };
enum Piece { WPAWN, WKNIGHT, WBISHOP, WROOK, WQUEEN, WKING, BPAWN, BKNIGHT, BBISHOP, BROOK, BQUEEN, BKING, PIECE_NB };

typedef signed __int8 S8;
typedef unsigned __int8 U8;
typedef signed __int16 S16;
typedef unsigned __int16 U16;
typedef signed __int64 S64;
typedef unsigned __int64 U64;
typedef unsigned __int16 Move;

typedef struct {
	U64 pieces[6], occupancy[2], hash;
	U8 squares[64];
	int stm, enPassantSquare, castlingRights, move50;
} Position;

typedef struct {
	U8 post;
	U8 stop;
	U8 depthLimit;
	U64 timeStart;
	U64 timeLimit;
	U64 nodes;
	U64 nodesLimit;
}SearchInfo;

typedef struct {
	U64 hash;
	S16 score;
	U16 move;
	S8 depth;
	U8 flagAndAge;
} TTEntry;

SearchInfo info;
Position pos;
TTEntry* tt;
U64 ttMask;
int transpositionTableAge;
int historyCount;
U64 historyHash[2048];
int historyTable[2][64][64], killerMoves[MAX_PLY + 4][2], evaluationHistory[MAX_PLY + 4];
int bestMoveAtRoot;

/* ---------- globals ---------- */
static U64 ZOBRIST_PIECE[2][6][64], ZOBRIST_ENPASS[64], ZOBRIST_CASTLE[16], ZOBRIST_SIDETOMOVE;
static U64 KNIGHT_ATTACKS[64], KING_ATTACKS[64], PAWN_ATTACKS[2][64], LINE_MASKS[3][64], FILE_MASKS[8], ADJACENT_FILES[8];
static U64 PAWN_MASKS[2][64], KING_SHIELD_1[2][64], KING_SHIELD_2[2][64];
static U8 ROOK_BLOCKERS_TABLE[8][64];
static int LINEAR_REDUCTION[64][64];

U64 bbFiles[8] = { FILE_A_BB, FILE_B_BB, FILE_C_BB, FILE_D_BB, FILE_E_BB, FILE_F_BB, FILE_G_BB, FILE_H_BB };
U64 bbRanks[8] = { RANK_1_BB, RANK_2_BB, RANK_3_BB, RANK_4_BB, RANK_5_BB, RANK_6_BB, RANK_7_BB, RANK_8_BB };

int insufVal[PT_NB] = { 5,2,3,5,5,0 };
int phaseVal[PT_NB] = { 0,1,1,2,4,0 };
U64 bbSquare[64];
U64 bbKnightAttack[64];
U64 bbKingAttack[64];
int mg_material[PT_NB] = { 82, 337, 365, 477, 1025, 0 };
int eg_material[PT_NB] = { 94, 281, 297, 512,  936, 0 };

int boardCastle[64] = {
	13, 15, 15, 15, 12, 15, 15, 14,
	15, 15, 15, 15, 15, 15, 15, 15,
	15, 15, 15, 15, 15, 15, 15, 15,
	15, 15, 15, 15, 15, 15, 15, 15,
	15, 15, 15, 15, 15, 15, 15, 15,
	15, 15, 15, 15, 15, 15, 15, 15,
	15, 15, 15, 15, 15, 15, 15, 15,
	 7, 15, 15, 15,  3, 15, 15, 11
};

int mg_pawn_table[64] = {
	  0,   0,   0,   0,   0,   0,  0,   0,
	 98, 134,  61,  95,  68, 126, 34, -11,
	 -6,   7,  26,  31,  65,  56, 25, -20,
	-14,  13,   6,  21,  23,  12, 17, -23,
	-27,  -2,  -5,  12,  17,   6, 10, -25,
	-26,  -4,  -4, -10,   3,   3, 33, -12,
	-35,  -1, -20, -23, -15,  24, 38, -22,
	  0,   0,   0,   0,   0,   0,  0,   0,
};

int eg_pawn_table[64] = {
	  0,   0,   0,   0,   0,   0,   0,   0,
	178, 173, 158, 134, 147, 132, 165, 187,
	 94, 100,  85,  67,  56,  53,  82,  84,
	 32,  24,  13,   5,  -2,   4,  17,  17,
	 13,   9,  -3,  -7,  -7,  -8,   3,  -1,
	  4,   7,  -6,   1,   0,  -5,  -1,  -8,
	 13,   8,   8,  10,  13,   0,   2,  -7,
	  0,   0,   0,   0,   0,   0,   0,   0,
};

int mg_knight_table[64] = {
	-167, -89, -34, -49,  61, -97, -15, -107,
	 -73, -41,  72,  36,  23,  62,   7,  -17,
	 -47,  60,  37,  65,  84, 129,  73,   44,
	  -9,  17,  19,  53,  37,  69,  18,   22,
	 -13,   4,  16,  13,  28,  19,  21,   -8,
	 -23,  -9,  12,  10,  19,  17,  25,  -16,
	 -29, -53, -12,  -3,  -1,  18, -14,  -19,
	-105, -21, -58, -33, -17, -28, -19,  -23,
};

int eg_knight_table[64] = {
	-58, -38, -13, -28, -31, -27, -63, -99,
	-25,  -8, -25,  -2,  -9, -25, -24, -52,
	-24, -20,  10,   9,  -1,  -9, -19, -41,
	-17,   3,  22,  22,  22,  11,   8, -18,
	-18,  -6,  16,  25,  16,  17,   4, -18,
	-23,  -3,  -1,  15,  10,  -3, -20, -22,
	-42, -20, -10,  -5,  -2, -20, -23, -44,
	-29, -51, -23, -15, -22, -18, -50, -64,
};

int mg_bishop_table[64] = {
	-29,   4, -82, -37, -25, -42,   7,  -8,
	-26,  16, -18, -13,  30,  59,  18, -47,
	-16,  37,  43,  40,  35,  50,  37,  -2,
	 -4,   5,  19,  50,  37,  37,   7,  -2,
	 -6,  13,  13,  26,  34,  12,  10,   4,
	  0,  15,  15,  15,  14,  27,  18,  10,
	  4,  15,  16,   0,   7,  21,  33,   1,
	-33,  -3, -14, -21, -13, -12, -39, -21,
};

int eg_bishop_table[64] = {
	-14, -21, -11,  -8, -7,  -9, -17, -24,
	 -8,  -4,   7, -12, -3, -13,  -4, -14,
	  2,  -8,   0,  -1, -2,   6,   0,   4,
	 -3,   9,  12,   9, 14,  10,   3,   2,
	 -6,   3,  13,  19,  7,  10,  -3,  -9,
	-12,  -3,   8,  10, 13,   3,  -7, -15,
	-14, -18,  -7,  -1,  4,  -9, -15, -27,
	-23,  -9, -23,  -5, -9, -16,  -5, -17,
};

int mg_rook_table[64] = {
	 32,  42,  32,  51, 63,  9,  31,  43,
	 27,  32,  58,  62, 80, 67,  26,  44,
	 -5,  19,  26,  36, 17, 45,  61,  16,
	-24, -11,   7,  26, 24, 35,  -8, -20,
	-36, -26, -12,  -1,  9, -7,   6, -23,
	-45, -25, -16, -17,  3,  0,  -5, -33,
	-44, -16, -20,  -9, -1, 11,  -6, -71,
	-19, -13,   1,  17, 16,  7, -37, -26,
};

int eg_rook_table[64] = {
	13, 10, 18, 15, 12,  12,   8,   5,
	11, 13, 13, 11, -3,   3,   8,   3,
	 7,  7,  7,  5,  4,  -3,  -5,  -3,
	 4,  3, 13,  1,  2,   1,  -1,   2,
	 3,  5,  8,  4, -5,  -6,  -8, -11,
	-4,  0, -5, -1, -7, -12,  -8, -16,
	-6, -6,  0,  2, -9,  -9, -11,  -3,
	-9,  2,  3, -1, -5, -13,   4, -20,
};

int mg_queen_table[64] = {
	-28,   0,  29,  12,  59,  44,  43,  45,
	-24, -39,  -5,   1, -16,  57,  28,  54,
	-13, -17,   7,   8,  29,  56,  47,  57,
	-27, -27, -16, -16,  -1,  17,  -2,   1,
	 -9, -26,  -9, -10,  -2,  -4,   3,  -3,
	-14,   2, -11,  -2,  -5,   2,  14,   5,
	-35,  -8,  11,   2,   8,  15,  -3,   1,
	 -1, -18,  -9,  10, -15, -25, -31, -50,
};

int eg_queen_table[64] = {
	 -9,  22,  22,  27,  27,  19,  10,  20,
	-17,  20,  32,  41,  58,  25,  30,   0,
	-20,   6,   9,  49,  47,  35,  19,   9,
	  3,  22,  24,  45,  57,  40,  57,  36,
	-18,  28,  19,  47,  31,  34,  39,  23,
	-16, -27,  15,   6,   9,  17,  10,   5,
	-22, -23, -30, -16, -16, -23, -36, -32,
	-33, -28, -22, -43,  -5, -32, -20, -41,
};

int mg_king_table[64] = {
	-65,  23,  16, -15, -56, -34,   2,  13,
	 29,  -1, -20,  -7,  -8,  -4, -38, -29,
	 -9,  24,   2, -16, -20,   6,  22, -22,
	-17, -20, -12, -27, -30, -25, -14, -36,
	-49,  -1, -27, -39, -46, -44, -33, -51,
	-14, -14, -22, -46, -44, -30, -15, -27,
	  1,   7,  -8, -64, -43, -16,   9,   8,
	-15,  36,  12, -54,   8, -28,  24,  14,
};

int eg_king_table[64] = {
	-74, -35, -18, -18, -11,  15,   4, -17,
	-12,  17,  14,  17,  17,  38,  23,  11,
	 10,  17,  23,  15,  20,  45,  44,  13,
	 -8,  22,  24,  27,  26,  33,  26,   3,
	-18,  -4,  21,  24,  27,  23,   9, -11,
	-19,  -3,  11,  21,  23,  16,   7,  -9,
	-27, -11,   4,  13,  14,   4,  -5, -17,
	-53, -34, -21, -11, -28, -14, -24, -43
};

int* mg_table[6] = {
	mg_pawn_table,
	mg_knight_table,
	mg_bishop_table,
	mg_rook_table,
	mg_queen_table,
	mg_king_table
};

int* eg_table[6] = {
	eg_pawn_table,
	eg_knight_table,
	eg_bishop_table,
	eg_rook_table,
	eg_queen_table,
	eg_king_table
};

int mg_pst[12][64];
int eg_pst[12][64];

void UciCommand(char* line);

static inline void TTClear() { memset(tt, 0, sizeof(TTEntry) * (ttMask + 1)); }
static inline U64 East(const U64 bb) { return (bb << 1) & ~FILE_A_BB; }
static inline U64 West(const U64 bb) { return (bb >> 1) & ~FILE_H_BB; }
static inline U64 North(const U64 bb) { return bb << 8; }
static inline U64 South(const U64 bb) { return bb >> 8; }
static inline U64 NW(const U64 bb) { return (bb << 7) & ~FILE_H_BB; }
static inline U64 NE(const U64 bb) { return (bb << 9) & ~FILE_A_BB; }
static inline U64 SW(const U64 bb) { return (bb >> 9) & ~FILE_H_BB; }
static inline U64 SE(const U64 bb) { return (bb >> 7) & ~FILE_A_BB; }
static inline int FileOf(int sq) { return sq & 7; }
static inline int RankOf(int sq) { return sq >> 3; }
static inline int MakePiece(int stm, int pt) { return stm * PT_NB + pt; }

static U64 Rand64() {
	static U64 next = 1;
	next = next * 12345104729 + 104723;
	return next;
}

static void ResetInfo() {
	info.timeStart = GET_TIME();
	info.timeLimit = 0;
	info.depthLimit = MAX_PLY;
	info.nodesLimit = 0;
	info.nodes = 0;
	info.stop = FALSE;
	info.post = TRUE;
}

/* ---------- attacks ---------- */
static U64 slidingAttacks(U64 occupied, int square, int direction) {
	U64 mask = LINE_MASKS[direction][square], frontier = occupied & mask, reflected = FLIP_BB(frontier);
	frontier -= BIT(square);
	reflected -= FLIP_BB(BIT(square));
	frontier ^= FLIP_BB(reflected);
	return frontier & mask;
}

static U64 KnightAttackBB(const U64 bb) {
	return (((bb << 15) | (bb >> 17)) & 0x7F7F7F7F7F7F7F7FULL) | (((bb << 17) | (bb >> 15)) & 0xFEFEFEFEFEFEFEFEULL) |
		(((bb << 10) | (bb >> 6)) & 0xFCFCFCFCFCFCFCFCULL) | (((bb << 6) | (bb >> 10)) & 0x3F3F3F3F3F3F3F3FULL);
}

static U64 KingAttackBB(const U64 bb) {
	return (bb << 8) | (bb >> 8) | (((bb >> 1) | (bb >> 9) | (bb << 7)) & 0x7F7F7F7F7F7F7F7FULL) |
		(((bb << 1) | (bb << 9) | (bb >> 7)) & 0xFEFEFEFEFEFEFEFEULL);
}

static U64 rookAttacks(int square, U64 occupied) {
	return slidingAttacks(occupied, square, 0) | ((U64)ROOK_BLOCKERS_TABLE[square & 7][(occupied >> ((square & 56) + 1)) & 63] << (square & 56));
}

static U64 bishopAttacks(int square, U64 occupied) {
	return slidingAttacks(occupied, square, 1) | slidingAttacks(occupied, square, 2);
}

static U64 attacksToSquare(Position* pos, int square, U64 occupied) {
	return (KNIGHT_ATTACKS[square] & pos->pieces[KNIGHT]) | (KING_ATTACKS[square] & pos->pieces[KING]) |
		(PAWN_ATTACKS[BLACK][square] & pos->pieces[PAWN] & pos->occupancy[WHITE]) |
		(PAWN_ATTACKS[WHITE][square] & pos->pieces[PAWN] & pos->occupancy[BLACK]) |
		(bishopAttacks(square, occupied) & (pos->pieces[BISHOP] | pos->pieces[QUEEN])) |
		(rookAttacks(square, occupied) & (pos->pieces[ROOK] | pos->pieces[QUEEN]));
}

static int isAttackedBy(Position* pos, int square, int byColor) {
	U64 occupied = pos->occupancy[0] | pos->occupancy[1], mask = pos->occupancy[byColor];
	return (KNIGHT_ATTACKS[square] & pos->pieces[KNIGHT] & mask) || (KING_ATTACKS[square] & pos->pieces[KING] & mask) ||
		(PAWN_ATTACKS[byColor ^ 1][square] & pos->pieces[PAWN] & mask) ||
		(bishopAttacks(square, occupied) & (pos->pieces[BISHOP] | pos->pieces[QUEEN]) & mask) ||
		(rookAttacks(square, occupied) & (pos->pieces[ROOK] | pos->pieces[QUEEN]) & mask);
}

/* ---------- init ---------- */
static void initializeEngine(void) {
	int colorIdx, pieceIdx, squareIdx, offsetIdx, fileIdx, rankIdx, direction;
	for (colorIdx = 0; colorIdx < 2; colorIdx++)
		for (pieceIdx = 0; pieceIdx < 6; pieceIdx++)
			for (squareIdx = 0; squareIdx < 64; squareIdx++)
				ZOBRIST_PIECE[colorIdx][pieceIdx][squareIdx] = Rand64();
	for (squareIdx = 1; squareIdx < 64; squareIdx++)
		ZOBRIST_ENPASS[squareIdx] = Rand64();
	for (squareIdx = 1; squareIdx < 16; squareIdx++)
		ZOBRIST_CASTLE[squareIdx] = Rand64();
	ZOBRIST_SIDETOMOVE = Rand64();

	static const int KNIGHT_DELTAS[8][2] = { {1, 2},  {2, 1},  {-1, 2},  {-2, 1},
											 {1, -2}, {2, -1}, {-1, -2}, {-2, -1} };
	for (squareIdx = 0; squareIdx < 64; squareIdx++) {
		fileIdx = squareIdx & 7;
		rankIdx = squareIdx >> 3;
		for (direction = 0; direction < 8; direction++) {
			int targetRank = rankIdx + KNIGHT_DELTAS[direction][0], targetFile = fileIdx + KNIGHT_DELTAS[direction][1];
			if (targetRank >= 0 && targetRank < 8 && targetFile >= 0 && targetFile < 8)
				KNIGHT_ATTACKS[squareIdx] |= BIT(targetRank * 8 + targetFile);
		}
		for (offsetIdx = -1; offsetIdx <= 1; offsetIdx++)
			for (direction = -1; direction <= 1; direction++) {
				int targetRank = rankIdx + offsetIdx, targetFile = fileIdx + direction;
				if ((offsetIdx || direction) && targetRank >= 0 && targetRank < 8 && targetFile >= 0 && targetFile < 8)
					KING_ATTACKS[squareIdx] |= BIT(targetRank * 8 + targetFile);
			}
		for (direction = -1; direction <= 1; direction += 2) {
			if (fileIdx + direction >= 0 && fileIdx + direction < 8) {
				if (rankIdx < 7)
					PAWN_ATTACKS[WHITE][squareIdx] |= BIT((rankIdx + 1) * 8 + fileIdx + direction);
				if (rankIdx > 0)
					PAWN_ATTACKS[BLACK][squareIdx] |= BIT((rankIdx - 1) * 8 + fileIdx + direction);
			}
		}
		for (offsetIdx = 0; offsetIdx < 64; offsetIdx++) {
			int targetRank = offsetIdx >> 3, targetFile = offsetIdx & 7;
			if (offsetIdx == squareIdx)
				continue;
			if (targetFile == fileIdx)
				LINE_MASKS[0][squareIdx] |= BIT(offsetIdx);
			if (targetRank - targetFile == rankIdx - fileIdx)
				LINE_MASKS[1][squareIdx] |= BIT(offsetIdx);
			if (targetRank + targetFile == rankIdx + fileIdx)
				LINE_MASKS[2][squareIdx] |= BIT(offsetIdx);
		}
		for (colorIdx = 0; colorIdx < 2; colorIdx++)
			for (offsetIdx = 0; offsetIdx < 64; offsetIdx++) {
				int targetRank = offsetIdx >> 3, targetFile = offsetIdx & 7, fileDelta = targetFile - fileIdx;
				if (colorIdx == WHITE ? targetRank > rankIdx : targetRank < rankIdx) {
					if (fileDelta >= -1 && fileDelta <= 1) {
						PAWN_MASKS[colorIdx][squareIdx] |= BIT(offsetIdx);
						if (colorIdx == WHITE ? targetRank == rankIdx + 1 : targetRank == rankIdx - 1)
							KING_SHIELD_1[colorIdx][squareIdx] |= BIT(offsetIdx);
						if (colorIdx == WHITE ? targetRank == rankIdx + 2 : targetRank == rankIdx - 2)
							KING_SHIELD_2[colorIdx][squareIdx] |= BIT(offsetIdx);
					}
				}
			}
	}
	for (fileIdx = 0; fileIdx < 8; fileIdx++) {
		FILE_MASKS[fileIdx] = 0x0101010101010101ULL << fileIdx;
		ADJACENT_FILES[fileIdx] = (fileIdx > 0 ? FILE_MASKS[fileIdx - 1] : 0) | (fileIdx < 7 ? FILE_MASKS[fileIdx + 1] : 0);
	}
	for (fileIdx = 0; fileIdx < 8; fileIdx++)
		for (squareIdx = 0; squareIdx < 64; squareIdx++) {
			int occupiedShifted = squareIdx << 1, attackBitmap = 0;
			for (direction = fileIdx + 1; direction < 8; direction++) {
				attackBitmap |= 1 << direction;
				if (occupiedShifted & (1 << direction))
					break;
			}
			for (direction = fileIdx - 1; direction >= 0; direction--) {
				attackBitmap |= 1 << direction;
				if (occupiedShifted & (1 << direction))
					break;
			}
			ROOK_BLOCKERS_TABLE[fileIdx][squareIdx] = attackBitmap;
		}

	for (squareIdx = 1; squareIdx < 64; squareIdx++)
		for (offsetIdx = 1; offsetIdx < 64; offsetIdx++)
			LINEAR_REDUCTION[squareIdx][offsetIdx] = (int)(0.75 + log(squareIdx) * log(offsetIdx) / 2.25);
	for (int pt = PAWN; pt <= KING; pt++)
		for (int sq = 0; sq < 64; sq++) {
			int mg = mg_material[pt] + mg_table[pt][FLIP_SQ(sq)];
			int eg = eg_material[pt] + eg_table[pt][FLIP_SQ(sq)];
			mg_pst[pt][sq] = mg;
			eg_pst[pt][sq] = eg;
			mg_pst[PT_NB + pt][FLIP_SQ(sq)] = mg;
			eg_pst[PT_NB + pt][FLIP_SQ(sq)] = eg;
		}
}

static int MakeMove(Position* pos, Move move) {
	int fromSquare = FROM(move), toSquare = TO(move), promotionPiece = PROMO(move);
	int ownColor = pos->stm;
	int opponentColor = ownColor ^ 1;
	int movedPiece = pos->squares[fromSquare];
	int capturedPiece = pos->squares[toSquare];
	int oldEnPassant = pos->enPassantSquare;

	pos->hash ^= ZOBRIST_ENPASS[oldEnPassant] ^ ZOBRIST_CASTLE[pos->castlingRights];
	pos->enPassantSquare = 0;
	pos->move50++;

	if (capturedPiece < EMPTY) {
		DEL(opponentColor, capturedPiece, toSquare);
		pos->move50 = 0;
	}
	DEL(ownColor, movedPiece, fromSquare);

	if (movedPiece == PAWN) {
		pos->move50 = 0;
		if (toSquare == oldEnPassant && oldEnPassant && (fromSquare & 7) != (toSquare & 7))
			DEL(opponentColor, PAWN, toSquare ^ 8);
		else if (toSquare - fromSquare == 16 || fromSquare - toSquare == 16)
			pos->enPassantSquare = (fromSquare + toSquare) >> 1;
		PUT(ownColor, promotionPiece ? promotionPiece : PAWN, toSquare);
	}
	else
		PUT(ownColor, movedPiece, toSquare);

	if (movedPiece == KING && (toSquare - fromSquare == 2 || fromSquare - toSquare == 2)) {
		int rookFromSquare = toSquare > fromSquare ? toSquare + 1 : toSquare - 2;
		int rookToSquare = toSquare > fromSquare ? toSquare - 1 : toSquare + 1;
		DEL(ownColor, ROOK, rookFromSquare);
		PUT(ownColor, ROOK, rookToSquare);
	}
	pos->castlingRights &= boardCastle[fromSquare] & boardCastle[toSquare];
	pos->hash ^= ZOBRIST_ENPASS[pos->enPassantSquare] ^ ZOBRIST_CASTLE[pos->castlingRights] ^ ZOBRIST_SIDETOMOVE;
	pos->stm = opponentColor;
	return !isAttackedBy(pos, LSB(pos->pieces[KING] & pos->occupancy[ownColor]), opponentColor);
}

static void SetFen(Position* pos, const char* fenString) {
	memset(pos, 0, sizeof * pos);
	memset(pos->squares, EMPTY, 64);
	int rankIdx = 7, fileIdx = 0;
	for (; *fenString && *fenString != ' '; fenString++) {
		if (*fenString == '/') {
			rankIdx--;
			fileIdx = 0;
		}
		else if (*fenString >= '1' && *fenString <= '8')
			fileIdx += *fenString - '0';
		else {
			const char* pieceCharPointer = strchr("pnbrqk", *fenString | 32);
			int pieceColor = *fenString < 'a';
			int pieceType = pieceCharPointer - "pnbrqk";
			PUT(pieceColor ? WHITE : BLACK, pieceType, rankIdx * 8 + fileIdx);
			fileIdx++;
		}
	}
	fenString++;
	pos->stm = (*fenString == 'b');
	fenString += 2;
	for (; *fenString && *fenString != ' '; fenString++)
		pos->castlingRights |= *fenString == 'K' ? 1 : *fenString == 'Q' ? 2 : *fenString == 'k' ? 4 : *fenString == 'q' ? 8 : 0;
	if (*fenString)
		fenString++;
	if (*fenString && *fenString != '-') {
		pos->enPassantSquare = (fenString[1] - '1') * 8 + (fenString[0] - 'a');
		fenString += 2;
	}
	else if (*fenString)
		fenString++;
	if (*fenString)
		pos->move50 = atoi(fenString + 1);
	pos->hash = Rand64();
}

/* ---------- move gen ---------- */
static int GenerateMoves(Position* pos, Move* moveList, int capturesOnly) {
	int moveCount = 0, ownColor = pos->stm, opponentColor = ownColor ^ 1;
	U64 occupied = pos->occupancy[0] | pos->occupancy[1], ownPieces = pos->occupancy[ownColor], opponentPieces = pos->occupancy[opponentColor];
	U64 targetSquares = capturesOnly ? opponentPieces : ~ownPieces;
	U64 pieceBitboard, targetBitboard;

	/* pawns */
	pieceBitboard = pos->pieces[PAWN] & ownPieces;
	while (pieceBitboard) {
		int fromSquare = LSB(pieceBitboard);
		pieceBitboard &= pieceBitboard - 1;
		int pawnRank = fromSquare >> 3, pawnDirection = ownColor ? -8 : 8;
		int isOnSeventhRank = ownColor ? (pawnRank == 1) : (pawnRank == 6);
		int isOnStartingRank = ownColor ? (pawnRank == 6) : (pawnRank == 1);
		int targetSquare = fromSquare + pawnDirection;

		if (!(occupied & BIT(targetSquare))) {
			if (isOnSeventhRank) {
				moveList[moveCount++] = MK(fromSquare, targetSquare, QUEEN);
				if (!capturesOnly) {
					moveList[moveCount++] = MK(fromSquare, targetSquare, KNIGHT);
					moveList[moveCount++] = MK(fromSquare, targetSquare, BISHOP);
					moveList[moveCount++] = MK(fromSquare, targetSquare, ROOK);
				}
			}
			else if (!capturesOnly) {
				moveList[moveCount++] = MK(fromSquare, targetSquare, 0);
				if (isOnStartingRank && !(occupied & BIT(targetSquare + pawnDirection)))
					moveList[moveCount++] = MK(fromSquare, targetSquare + pawnDirection, 0);
			}
		}
		targetBitboard = PAWN_ATTACKS[ownColor][fromSquare] & (opponentPieces | (pos->enPassantSquare ? BIT(pos->enPassantSquare) : 0));
		while (targetBitboard) {
			targetSquare = LSB(targetBitboard);
			targetBitboard &= targetBitboard - 1;
			if (isOnSeventhRank) {
				moveList[moveCount++] = MK(fromSquare, targetSquare, QUEEN);
				if (!capturesOnly) {
					moveList[moveCount++] = MK(fromSquare, targetSquare, KNIGHT);
					moveList[moveCount++] = MK(fromSquare, targetSquare, BISHOP);
					moveList[moveCount++] = MK(fromSquare, targetSquare, ROOK);
				}
			}
			else
				moveList[moveCount++] = MK(fromSquare, targetSquare, 0);
		}
	}

	/* pieces */
	for (int pieceType = KNIGHT; pieceType <= QUEEN; pieceType++) {
		pieceBitboard = pos->pieces[pieceType] & ownPieces;
		while (pieceBitboard) {
			int fromSquare = LSB(pieceBitboard);
			pieceBitboard &= pieceBitboard - 1;
			U64 attacks = pieceType == KNIGHT ? KNIGHT_ATTACKS[fromSquare]
				: pieceType == BISHOP ? bishopAttacks(fromSquare, occupied)
				: pieceType == ROOK ? rookAttacks(fromSquare, occupied)
				: bishopAttacks(fromSquare, occupied) | rookAttacks(fromSquare, occupied);
			attacks &= targetSquares;
			while (attacks) {
				int targetSquare = LSB(attacks);
				attacks &= attacks - 1;
				moveList[moveCount++] = MK(fromSquare, targetSquare, 0);
			}
		}
	}

	/* king */
	int kingSqu = LSB(pos->pieces[KING] & ownPieces);
	targetBitboard = KING_ATTACKS[kingSqu] & targetSquares;
	while (targetBitboard) {
		int targetSquare = LSB(targetBitboard);
		targetBitboard &= targetBitboard - 1;
		moveList[moveCount++] = MK(kingSqu, targetSquare, 0);
	}

	/* castling */
	if (!capturesOnly) {
		int castleRights = pos->castlingRights >> (ownColor * 2), homeRank = ownColor * 56;
		if ((castleRights & 1) && !(occupied & (0x60ULL << homeRank)) && !isAttackedBy(pos, 4 + homeRank, opponentColor) &&
			!isAttackedBy(pos, 5 + homeRank, opponentColor))
			moveList[moveCount++] = MK(4 + homeRank, 6 + homeRank, 0);
		if ((castleRights & 2) && !(occupied & (0x0EULL << homeRank)) && !isAttackedBy(pos, 4 + homeRank, opponentColor) &&
			!isAttackedBy(pos, 3 + homeRank, opponentColor))
			moveList[moveCount++] = MK(4 + homeRank, 2 + homeRank, 0);
	}
	return moveCount;
}

/* ---------- SEE ---------- */
static const int PIECE_VALUES[7] = { 100, 320, 330, 500, 900, 20000, 0 };

static int StaticExchangeEvaluation(Position* pos, Move move) {
	int fromSquare = FROM(move), toSquare = TO(move), exchangeDepth = 0, exchangeGain[34];
	int movedPieceType = pos->squares[fromSquare], ownColor = pos->stm;
	U64 occupied = pos->occupancy[0] | pos->occupancy[1], bbFrom = BIT(fromSquare), attacker, attackerBit;

	exchangeGain[0] = PIECE_VALUES[pos->squares[toSquare]];
	if (movedPieceType == PAWN && toSquare == pos->enPassantSquare && pos->squares[toSquare] == EMPTY)
		exchangeGain[0] = 100;

	for (;;) {
		exchangeDepth++;
		exchangeGain[exchangeDepth] = PIECE_VALUES[movedPieceType] - exchangeGain[exchangeDepth - 1];
		if (exchangeGain[exchangeDepth - 1] < 0 && exchangeGain[exchangeDepth] < 0)
			break;
		occupied ^= bbFrom;
		attacker = attacksToSquare(pos, toSquare, occupied) & occupied;
		ownColor ^= 1;
		attackerBit = attacker & pos->occupancy[ownColor];
		if (!attackerBit)
			break;
		for (movedPieceType = 0; !(attackerBit & pos->pieces[movedPieceType]); movedPieceType++)
			;
		bbFrom = attackerBit & pos->pieces[movedPieceType];
		bbFrom &= -bbFrom;
	}
	while (--exchangeDepth)
		exchangeGain[exchangeDepth - 1] = -max(-exchangeGain[exchangeDepth - 1], exchangeGain[exchangeDepth]);
	return exchangeGain[0];
}

static U64 Attacks(int pt, int sq, U64 blockers) {
	switch (pt) {
	case KNIGHT:
		return bbKnightAttack[sq];
	case BISHOP:
		return  bishopAttacks(sq, blockers);
	case ROOK:
		return  rookAttacks(sq, blockers);
	case QUEEN:
		return  bishopAttacks(sq, blockers) | rookAttacks(sq, blockers);
	case KING:
		return bbKingAttack[sq];
	default:
		return 0;
	}
}

static int EvalPosition(Position* pos) {
	int phase = 0;
	int score = 0;
	int scoreMg = 0;
	int scoreEg = 0;
	int insufficient[2] = { 0 };
	U64 bbBlockers = pos->occupancy[WHITE] | pos->occupancy[BLACK];
	for (int stm = WHITE; stm < COLOR_NB; ++stm) {
		U64 occUs = pos->occupancy[stm];
		U64 occEn = pos->occupancy[!stm];
		U64 bbStart1 = occEn & pos->pieces[PAWN];
		U64 bbControl1 = stm ? NW(bbStart1) | NE(bbStart1) : SW(bbStart1) | SE(bbStart1);
		for (int pt = PAWN; pt < PT_NB; ++pt) {
			int piece = MakePiece(stm, pt);
			U64 copy = occUs & pos->pieces[pt];
			while (copy) {
				const int fr = (int)LSB(copy);
				copy &= copy - 1;
				scoreMg += mg_pst[piece][fr];
				scoreEg += eg_pst[piece][fr];
				phase += phaseVal[pt];
				insufficient[stm] += insufVal[pt];
				if (pt > PAWN && pt < KING) {
					U64 bbAttack = Attacks(pt, fr, bbBlockers);
					score += COUNT(bbAttack & ~bbControl1 & ~occUs);
				}
			}
		}
		U64 bbStart0 = occUs & pos->pieces[KING];
		U64 file0 = bbFiles[FileOf(LSB(bbStart0))];
		file0 |= East(file0) | West(file0);
		U64 bbAttack0 = file0 & ~(FILE_D_BB | FILE_E_BB);
		bbAttack0 &= occUs & pos->pieces[PAWN];
		scoreMg += COUNT(bbAttack0 & (stm ? RANK_7_BB : RANK_2_BB)) * 16;
		scoreMg += COUNT(bbAttack0 & (stm ? RANK_6_BB : RANK_3_BB)) * 8;
		score = -score;
		scoreMg = -scoreMg;
		scoreEg = -scoreEg;
	}
	if (phase > 24) phase = 24;
	score += (scoreMg * phase + scoreEg * (24 - phase)) / 24;
	if (max(insufficient[0], insufficient[1]) < 5)return 0;
	if (insufficient[score < 0] < 4)return 0;
	score = (100 - pos->move50) * score / 100;
	return pos->stm ? -score : score;
}

static int InputAvailable() {
	static int init = 0, pipe;
	static HANDLE inh;
	DWORD dw;
	if (!init) {
		init = 1;
		inh = GetStdHandle(STD_INPUT_HANDLE);
		pipe = !GetConsoleMode(inh, &dw);
		if (!pipe) {
			SetConsoleMode(inh, dw & ~(ENABLE_MOUSE_INPUT | ENABLE_WINDOW_INPUT));
			FlushConsoleInputBuffer(inh);
		}
	}
	if (pipe) {
		if (!PeekNamedPipe(inh, NULL, 0, NULL, &dw, NULL))
			return 1;
		return dw > 0;
	}
	else {
		GetNumberOfConsoleInputEvents(inh, &dw);
		return dw > 1;
	}
}

static int CheckUp() {
	if ((++info.nodes & 0xffff) == 0) {
		if (info.timeLimit && GET_TIME() - info.timeStart > info.timeLimit)
			info.stop = TRUE;
		if (info.nodesLimit && info.nodes > info.nodesLimit)
			info.stop = TRUE;
		if (InputAvailable()) {
			char line[4000];
			fgets(line, sizeof(line), stdin);
			UciCommand(line);
		}
	}
	return info.stop;
}

static void scoreMoves(Position* pos, Move* moveList, int* moveScores, int moveCount, Move transpositionTableMove, int depth) {
	for (int moveIdx = 0; moveIdx < moveCount; moveIdx++) {
		Move currentMove = moveList[moveIdx];
		int fromSq = FROM(currentMove), toSq = TO(currentMove), movingPiece = pos->squares[fromSq], capturedPiece = pos->squares[toSq],
			promotionPiece = PROMO(currentMove);
		int isCapture = capturedPiece < EMPTY || (movingPiece == PAWN && toSq == pos->enPassantSquare && pos->enPassantSquare);
		int moveScore;
		if (currentMove == transpositionTableMove)
			moveScore = 100000000;
		else if (isCapture) {
			int capturedValue = capturedPiece < EMPTY ? PIECE_VALUES[capturedPiece] : 100;
			moveScore = (capturedValue >= PIECE_VALUES[movingPiece] || StaticExchangeEvaluation(pos, currentMove) >= 0) ? 2000000 : -1000000;
			moveScore += capturedValue * 8 - movingPiece;
			if (promotionPiece == QUEEN)
				moveScore += 100000;
			else if (promotionPiece)
				moveScore = -3000000;
		}
		else if (promotionPiece)
			moveScore = promotionPiece == QUEEN ? 1900000 : -3000000;
		else if (currentMove == killerMoves[depth][0])
			moveScore = 1500000;
		else if (currentMove == killerMoves[depth][1])
			moveScore = 1400000;
		else
			moveScore = historyTable[pos->stm][fromSq][toSq];
		moveScores[moveIdx] = moveScore;
	}
}

static void MoveToStr(Move move, char* stringBuffer) {
	stringBuffer[0] = 'a' + (FROM(move) & 7);
	stringBuffer[1] = '1' + (FROM(move) >> 3);
	stringBuffer[2] = 'a' + (TO(move) & 7);
	stringBuffer[3] = '1' + (TO(move) >> 3);
	int promotionPiece = PROMO(move);
	stringBuffer[4] = promotionPiece ? "?nbrq"[promotionPiece] : 0;
	stringBuffer[5] = 0;
}

static int IsPseudolegalMove(Position* pos, Move move) {
	Move moveList[256];
	int moveCount = GenerateMoves(pos, moveList, 0);
	for (int i = 0; i < moveCount; i++)
		if (moveList[i] == move)
			return TRUE;
	return FALSE;
}

static void PrintPv(const Position* pos, const Move move) {
	if (!IsPseudolegalMove(pos, move))
		return;
	const Position npos = *pos;
	if (!MakeMove(&npos, move))
		return;
	char uci[8];
	MoveToStr(move, uci);
	printf(" %s", uci);
	TTEntry* ttEntry = &tt[npos.hash & ttMask];
	if (ttEntry->hash != npos.hash || IsRepetition(&npos))
		return;
	historyHash[historyCount++] = npos.hash;
	PrintPv(&npos, ttEntry->move);
	historyCount--;
}

static void PrintInfo(Position* pos, int depth, int score) {
	printf("info depth %d score ", depth);
	if (abs(score) < MATE - MAX_PLY)
		printf("cp %d", score);
	else
		printf("mate %d", (score > 0 ? (MATE - score + 1) >> 1 : -(MATE + score) >> 1));
	printf(" time %lld", GET_TIME() - info.timeStart);
	printf(" nodes %lld", info.nodes);
	printf(" hashfull %d pv", Permill());
	PrintPv(pos, bestMoveAtRoot);
	printf("\n");
}

static int SearchQuiescence(Position* pos, int alpha, int beta, int ply) {
	int inCheck, bestScore = -INF, staticEval = 0, moveCount, score, legalMovesFound = 0;
	Move moveList[256];
	int moveScores[256];

	if (CheckUp())
		return 0;
	if (ply >= MAX_PLY)
		return EvalPosition(pos);

	inCheck = isAttackedBy(pos, LSB(pos->pieces[KING] & pos->occupancy[pos->stm]), pos->stm ^ 1);
	if (!inCheck) {
		bestScore = staticEval = EvalPosition(pos);
		if (bestScore >= beta)
			return bestScore;
		if (bestScore > alpha)
			alpha = bestScore;
	}

	moveCount = GenerateMoves(pos, moveList, !inCheck);
	scoreMoves(pos, moveList, moveScores, moveCount, 0, ply);

	for (int moveIdx = 0; moveIdx < moveCount; moveIdx++) {
		int nextMoveIdx = moveIdx, otherIdx;
		for (otherIdx = moveIdx + 1; otherIdx < moveCount; otherIdx++)
			if (moveScores[otherIdx] > moveScores[nextMoveIdx])
				nextMoveIdx = otherIdx;
		Move currentMove = moveList[nextMoveIdx];
		moveList[nextMoveIdx] = moveList[moveIdx];
		moveList[moveIdx] = currentMove;
		otherIdx = moveScores[nextMoveIdx];
		moveScores[nextMoveIdx] = moveScores[moveIdx];
		moveScores[moveIdx] = otherIdx;

		if (!inCheck) {
			if (moveScores[moveIdx] < 0)
				continue;
			int captureValue = pos->squares[TO(currentMove)] < EMPTY ? PIECE_VALUES[pos->squares[TO(currentMove)]] : 100;
			if (!PROMO(currentMove) && staticEval + captureValue + 200 < alpha)
				continue;
		}

		Position nextBoardState = *pos;
		if (!MakeMove(&nextBoardState, currentMove))
			continue;
		legalMovesFound++;
		score = -SearchQuiescence(&nextBoardState, -beta, -alpha, ply + 1);
		if (info.stop)
			return 0;
		if (score > bestScore) {
			bestScore = score;
			if (score > alpha) {
				alpha = score;
				if (alpha >= beta)
					break;
			}
		}
	}
	if (inCheck && !legalMovesFound)
		return -MATE + ply;
	return bestScore;
}

static int SearchAlpha(Position* pos, int depth, int alpha, int beta, int ply, int nullMoveAllowed) {
	int isPrincipalVariation = beta - alpha > 1, inCheck, score, bestScore = -INF, bestMove = 0, legalMoves = 0, staticEval = -INF,
		improving = 0;
	int moveCount, quietMoveCount = 0, originalAlpha = alpha;
	Move moveList[256], quietMoves[64];
	int moveScores[256];

	if (ply) {
		if (pos->move50 >= 100 || IsRepetition(pos))
			return 0;
		if (!(pos->pieces[PAWN] | pos->pieces[ROOK] | pos->pieces[QUEEN]) && COUNT(pos->pieces[KNIGHT] | pos->pieces[BISHOP]) < 2)
			return 0;
		if (alpha < -MATE + ply)
			alpha = -MATE + ply;
		if (beta > MATE - ply - 1)
			beta = MATE - ply - 1;
		if (alpha >= beta)
			return alpha;
	}
	inCheck = isAttackedBy(pos, LSB(pos->pieces[KING] & pos->occupancy[pos->stm]), pos->stm ^ 1);
	if (inCheck)
		depth++;
	if (depth <= 0)
		return SearchQuiescence(pos, alpha, beta, ply);
	if (ply >= MAX_PLY - 1)
		return EvalPosition(pos);
	if (CheckUp())
		return 0;

	TTEntry* ttEntry = &tt[pos->hash & ttMask];
	Move transpositionTableMove = 0;
	if (ttEntry->hash == pos->hash) {
		transpositionTableMove = ttEntry->move;
		if (!isPrincipalVariation && ttEntry->depth >= depth) {
			int storedScore = ttEntry->score, scoreFlag = ttEntry->flagAndAge & 3;
			if (storedScore > MATE - MAX_PLY)
				storedScore -= ply;
			else if (storedScore < -MATE + MAX_PLY)
				storedScore += ply;
			if (scoreFlag == 1 || (scoreFlag == 2 && storedScore >= beta) || (scoreFlag == 3 && storedScore <= alpha))
				return storedScore;
		}
	}

	if (!inCheck)
		staticEval = EvalPosition(pos);
	evaluationHistory[ply] = staticEval;
	improving = ply >= 2 && !inCheck && evaluationHistory[ply - 2] > -INF && staticEval > evaluationHistory[ply - 2];

	if (!isPrincipalVariation && !inCheck && ply) {
		if (depth <= 6 && staticEval - 80 * (depth - improving) >= beta)
			return staticEval;
		if (nullMoveAllowed && depth >= 3 && staticEval >= beta && (pos->occupancy[pos->stm] & ~(pos->pieces[PAWN] | pos->pieces[KING]))) {
			Position npos = *pos;
			npos.hash ^= ZOBRIST_ENPASS[npos.enPassantSquare] ^ ZOBRIST_SIDETOMOVE;
			npos.enPassantSquare = 0;
			npos.stm ^= 1;
			npos.move50++;
			int reduction = 3 + depth / 3 + (staticEval - beta > 600 ? 3 : (staticEval - beta) / 200);
			score = -SearchAlpha(&npos, depth - 1 - reduction, -beta, -beta + 1, ply + 1, 0);
			if (info.stop)
				return 0;
			if (score >= beta)
				return score >= MATE - MAX_PLY ? beta : score;
		}
	}

	if (!transpositionTableMove && depth >= 4)
		depth--;
	moveCount = GenerateMoves(pos, moveList, 0);
	scoreMoves(pos, moveList, moveScores, moveCount, transpositionTableMove, ply);
	historyHash[historyCount++] = pos->hash;
	for (int moveIdx = 0; moveIdx < moveCount; moveIdx++) {
		int bestIdx = moveIdx, otherIdx;
		for (otherIdx = moveIdx + 1; otherIdx < moveCount; otherIdx++)
			if (moveScores[otherIdx] > moveScores[bestIdx])
				bestIdx = otherIdx;
		Move currentMove = moveList[bestIdx];
		moveList[bestIdx] = moveList[moveIdx];
		moveList[moveIdx] = currentMove;
		otherIdx = moveScores[bestIdx];
		moveScores[bestIdx] = moveScores[moveIdx];
		moveScores[moveIdx] = otherIdx;

		int fromSq = FROM(currentMove), toSq = TO(currentMove), movingPiece = pos->squares[fromSq], promotionPiece = PROMO(currentMove);
		int isCapture = pos->squares[toSq] < EMPTY || (movingPiece == PAWN && toSq == pos->enPassantSquare && pos->enPassantSquare);
		int isQuiet = !isCapture && !promotionPiece;

		Position npos = *pos;
		if (!MakeMove(&npos, currentMove))
			continue;

		int isMovingIntoCheck = isAttackedBy(&npos, LSB(npos.pieces[KING] & npos.occupancy[npos.stm]), npos.stm ^ 1);

		if (!isPrincipalVariation && !inCheck && bestScore > -MATE + MAX_PLY && legalMoves > 0 && !isMovingIntoCheck) {
			if (isQuiet) {
				if (depth <= 8 && legalMoves >= (3 + depth * depth) / (2 - improving))
					continue;
				if (depth <= 6 && staticEval + 100 + 80 * depth <= alpha)
					continue;
				if (depth <= 6 && StaticExchangeEvaluation(pos, currentMove) < -25 * depth * depth)
					continue;
			}
			else if (isCapture && !promotionPiece && depth <= 4 && moveScores[moveIdx] < 0)
				continue;
		}

		legalMoves++;
		if (isQuiet && quietMoveCount < 64)
			quietMoves[quietMoveCount++] = currentMove;

		int r = 0;
		if (depth >= 3 && legalMoves > 1 && (isQuiet || (isCapture && moveScores[moveIdx] < 0))) {
			r = LINEAR_REDUCTION[depth < 64 ? depth : 63][legalMoves < 64 ? legalMoves : 63];
			if (!isPrincipalVariation)
				r++;
			if (isMovingIntoCheck || inCheck)
				r--;
			if (improving)
				r--;
			if (isQuiet)
				r -= historyTable[pos->stm][fromSq][toSq] / 5000;
			if (r > depth - 2)
				r = depth - 2;
			if (r < 0)
				r = 0;
		}

		if (legalMoves == 1)
			score = -SearchAlpha(&npos, depth - 1, -beta, -alpha, ply + 1, 1);
		else {
			score = -SearchAlpha(&npos, depth - 1 - r, -alpha - 1, -alpha, ply + 1, 1);
			if (score > alpha && r)
				score = -SearchAlpha(&npos, depth - 1, -alpha - 1, -alpha, ply + 1, 1);
			if (score > alpha && score < beta)
				score = -SearchAlpha(&npos, depth - 1, -beta, -alpha, ply + 1, 1);
		}
		if (info.stop)
			break;

		if (score > bestScore) {
			bestScore = score;
			bestMove = currentMove;
			if (score > alpha) {
				alpha = score;
				if (!ply) {
					bestMoveAtRoot = currentMove;
					if (info.post)
						PrintInfo(pos, depth, bestScore);
				}
				if (alpha >= beta) {
					if (isQuiet) {
						if (killerMoves[ply][0] != currentMove) {
							killerMoves[ply][1] = killerMoves[ply][0];
							killerMoves[ply][0] = currentMove;
						}
						int bonusValue = depth * depth > 400 ? 400 : depth * depth;
						int ownColor = pos->stm;
						for (otherIdx = 0; otherIdx < quietMoveCount; otherIdx++) {
							Move quietMove = quietMoves[otherIdx];
							int* historyPtr = &historyTable[ownColor][FROM(quietMove)][TO(quietMove)];
							int delta = (quietMove == currentMove) ? bonusValue : -bonusValue;
							*historyPtr += delta - *historyPtr * (delta < 0 ? -delta : delta) / 16384;
						}
					}
					break;
				}
			}
		}
	}
	historyCount--;
	if (info.stop)
		return 0;
	if (!legalMoves)
		return inCheck ? -MATE + ply : 0;
	int storageScore = bestScore;
	if (storageScore > MATE - MAX_PLY)
		storageScore += ply;
	else if (storageScore < -MATE + MAX_PLY)
		storageScore -= ply;

	ttEntry->hash = pos->hash;
	ttEntry->score = storageScore;
	ttEntry->move = bestMove;
	ttEntry->depth = depth;
	ttEntry->flagAndAge = (bestScore >= beta ? 2 : bestScore > originalAlpha ? 1 : 3) | (transpositionTableAge << 2);
	return bestScore;
}

static int parseArgument(const char* lineBuffer, const char* keyword, int defaultValue) {
	const char* found = strstr(lineBuffer, keyword);
	return found ? atoi(found + strlen(keyword)) : defaultValue;
}

static int Permill() {
	int pm = 0;
	for (int n = 0; n < 1000; n++)
		if (tt[n].hash)
			pm++;
	return pm;
}

static int IsRepetition(Position* pos) {
	int limit = max(0, historyCount - pos->move50);
	for (int n = historyCount - 4; n >= limit; n -= 2)
		if (historyHash[n] == pos->hash)
			return TRUE;
	return FALSE;
}

static void SearchIteratively(Position* pos) {
	transpositionTableAge = (transpositionTableAge + 1) & 63;
	memset(killerMoves, 0, sizeof killerMoves);
	TTClear();
	int score = 0;
	int alpha = -MATE;
	int beta = MATE;
	for (int depth = 1; depth <= info.depthLimit; ++depth) {
		int aspH = 16, aspL = 16;
		do {
			if (depth > 4) {
				alpha = score - aspL;
				beta = score + aspH;
			}
			score = SearchAlpha(pos, depth, alpha, beta, 0, 0);
			if (score <= alpha) {
				alpha -= aspL;
				aspL *= 2;
			}
			else if (score >= beta) {
				beta += aspH;
				aspH *= 2;
			}
			else
				break;
		} while (!info.stop);
		if (info.stop)
			break;
		if (info.timeLimit && GET_TIME() - info.timeStart > info.timeLimit / 2)
			break;
	}
	if (info.post) {
		char uci[8];
		MoveToStr(bestMoveAtRoot, uci);
		printf("bestmove %s\n", uci);
	}
}

static inline void PerftDriver(Position* pos, int depth) {
	Move moves[256];
	const int num_moves = GenerateMoves(pos, moves, 0);
	for (int n = 0; n < num_moves; n++) {
		Position npos = *pos;
		if (!MakeMove(&npos, moves[n])) {
			continue;
		}
		if (depth)
			PerftDriver(&npos, depth - 1);
		else
			info.nodes++;
	}
}

static int ShrinkNumber(U64 n) {
	if (n < 10e3)
		return 0;
	if (n < 10e6)
		return 1;
	if (n < 10e9)
		return 2;
	return 3;
}

static void PrintSummary(U64 time, U64 nodes) {
	U64 nps = (nodes * 1000) / max(time, 1);
	const char* units[] = { "", "k", "m", "g" };
	int sn = ShrinkNumber(nps);
	int p = pow(10, sn * 3);
	int b = pow(10, 3);
	printf("-----------------------------\n");
	printf("Time        : %llu\n", time);
	printf("Nodes       : %llu\n", nodes);
	printf("Nps         : %llu (%llu%s/s)\n", nps, nps / p, units[sn]);
	printf("-----------------------------\n");
}

static void PrintPerformanceHeader() {
	printf("-----------------------------\n");
	printf("ply      time        nodes\n");
	printf("-----------------------------\n");
}

//performance test
static void UciPerformance(Position* pos) {
	ResetInfo();
	PrintPerformanceHeader();
	info.depthLimit = 0;
	U64 elapsed = 0;
	while (elapsed < 4000) {
		info.nodes = 0;
		info.timeStart = GET_TIME();
		PerftDriver(pos, info.depthLimit++);
		elapsed = GET_TIME() - info.timeStart;
		printf(" %2d. %8llu %12llu\n", info.depthLimit, elapsed, info.nodes);
	}
	PrintSummary(elapsed, info.nodes);
}

//start benchmark
static void UciBench(Position* pos) {
	ResetInfo();
	PrintPerformanceHeader();
	info.depthLimit = 0;
	info.post = FALSE;
	U64 elapsed = 0;
	while (elapsed < 8000) {
		++info.depthLimit;
		SearchIteratively(pos);
		elapsed = GET_TIME() - info.timeStart;
		printf(" %2d. %8llu %12llu\n", info.depthLimit, elapsed, info.nodes);
	}
	PrintSummary(elapsed, info.nodes);
}

static void ParseGo(char* command) {
	ResetInfo();
	int wtime = 0;
	int btime = 0;
	int winc = 0;
	int binc = 0;
	int movestogo = 32;
	char* argument = NULL;
	if (argument = strstr(command, "binc"))
		binc = atoi(argument + 5);
	if (argument = strstr(command, "winc"))
		winc = atoi(argument + 5);
	if (argument = strstr(command, "wtime"))
		wtime = max(1, atoi(argument + 6));
	if (argument = strstr(command, "btime"))
		btime = max(1, atoi(argument + 6));
	if ((argument = strstr(command, "movestogo")))
		movestogo = atoi(argument + 10);
	if ((argument = strstr(command, "movetime")))
		info.timeLimit = atoi(argument + 9);
	if ((argument = strstr(command, "depth")))
		info.depthLimit = atoi(argument + 6);
	if (argument = strstr(command, "nodes"))
		info.nodesLimit = atoi(argument + 5);
	int time = pos.stm ? btime : wtime;
	int inc = pos.stm ? binc : winc;
	if (time)
		info.timeLimit = max(1, min(time / movestogo + inc, time / 2));
	SearchIteratively(&pos);
}

static Move StrToMove(const char* moveString) {
	int fromSquare = moveString[0] - 'a' + (moveString[1] - '1') * 8;
	int toSquare = moveString[2] - 'a' + (moveString[3] - '1') * 8;
	int promotionPiece = 0;
	switch (moveString[4]) {
	case 'n':
		promotionPiece = KNIGHT;
		break;
	case 'b':
		promotionPiece = BISHOP;
		break;
	case 'r':
		promotionPiece = ROOK;
		break;
	case 'q':
		promotionPiece = QUEEN;
		break;
	}
	Move moveList[256];
	int moveCount = GenerateMoves(&pos, moveList, 0);
	for (int i = 0; i < moveCount; i++)
		if (FROM(moveList[i]) == fromSquare && TO(moveList[i]) == toSquare && PROMO(moveList[i]) == promotionPiece)
			return moveList[i];
	return 0;
}

static void ParsePosition(char* commandLine) {
	char* pointer;
	if ((pointer = strstr(commandLine, "startpos")))
		SetFen(&pos, START_FEN);
	else if ((pointer = strstr(commandLine, "fen ")))
		SetFen(&pos, pointer + 4);
	historyCount = 0;
	pointer = strstr(commandLine, "moves");
	if (pointer) {
		pointer += 5;
		while (*pointer) {
			while (*pointer == ' ')
				pointer++;
			if (*pointer < 'a' || *pointer > 'h')
				break;
			int fromSquare = pointer[0] - 'a' + (pointer[1] - '1') * 8;
			int toSquare = pointer[2] - 'a' + (pointer[3] - '1') * 8;
			int promotionPiece = 0, moveCount, moveIdx;
			Move moveList[256];
			if (pointer[4] >= 'a' && pointer[4] <= 'z' && pointer[4] != ' ')
				promotionPiece = (int)(strchr("?nbrq", pointer[4]) - "?nbrq");
			moveCount = GenerateMoves(&pos, moveList, 0);
			for (moveIdx = 0; moveIdx < moveCount; moveIdx++)
				if (FROM(moveList[moveIdx]) == fromSquare && TO(moveList[moveIdx]) == toSquare && PROMO(moveList[moveIdx]) == promotionPiece) {
					historyHash[historyCount++] = pos.hash;
					MakeMove(&pos, moveList[moveIdx]);
					break;
				}
			if (!pos.move50)
				historyCount = 0;
			while (*pointer && *pointer != ' ' && *pointer != '\n')
				pointer++;
		}
	}
}

static void InitBitboards() {
	for (int sq = 0; sq < 64; ++sq) {
		U64 bb = BIT(sq);
		bbSquare[sq] = bb;
		bbKnightAttack[sq] = KnightAttackBB(bb);
		bbKingAttack[sq] = KingAttackBB(bb);
	}
}

static void InitTT(U64 mb) {
	U64 ttSize = 1;
	while (ttSize < mb * 1e6 / sizeof(TTEntry))
		ttSize <<= 1;
	ttMask = ttSize - 1;
	free(tt);
	tt = (TTEntry*)malloc(sizeof(TTEntry) * ttSize);
	TTClear();
}

static int PieceOnSquare(Position* pos, int sq) {
	U64 bb = BIT(sq);
	for (int pt = 0; pt < PT_NB; ++pt)
		if (pos->pieces[pt] & bb)
			return (pos->occupancy[WHITE] & bb) ? pt : PT_NB + pt;
	return PIECE_NB;
}

static void PrintBoard(Position* pos) {
	const char* s = "   +---+---+---+---+---+---+---+---+\n";
	const char* t = "     A   B   C   D   E   F   G   H\n";
	printf(t);
	for (int r = 7; r >= 0; r--) {
		printf(s);
		printf(" %d |", r + 1);
		for (int f = 0; f < 8; f++) {
			int sq = r * 8 + f;
			int piece = PieceOnSquare(pos, sq);
			printf(" %c |", "ANBRQKanbrqk "[piece]);
		}
		printf(" %d \n", r + 1);
	}
	printf(s);
	printf(t);
	char castling[5] = "KQkq";
	for (int n = 0; n < 4; n++)
		if (!(pos->castlingRights & (1 << n)))
			castling[n] = '-';
	printf("side     : %16s\n", pos->stm ? "black" : "white");
	printf("castling : %16s\n", castling);
	printf("score    : %16d\n", EvalPosition(pos));
}

void UciCommand(char* line) {
	if (!strncmp(line, "uci", 3) && line[3] == '\n') {
		printf("id name %s\n", NAME);
		puts("option name Hash type spin default 64 min 1 max 4096");
		puts("uciok");
	}
	else if (!strncmp(line, "isready", 7))
		puts("readyok");
	else if (!strncmp(line, "ucinewgame", 10)) {
		memset(tt, 0, (ttMask + 1) * sizeof(TTEntry));
		memset(historyTable, 0, sizeof historyTable);
	}
	else if (!strncmp(line, "position", 8))
		ParsePosition(line);
	else if (!strncmp(line, "go", 2))
		ParseGo(line);
	else if (!strncmp(line, "setoption", 9)) {
		char* optionValue = strstr(line, "value ");
		if (optionValue && strstr(line, "Hash"))
			InitTT(atoi(optionValue + 6));
	}
	else if (!strncmp(line, "perft", 5))UciPerformance(&pos);
	else if (!strncmp(line, "bench", 5))UciBench(&pos);
	else if (!strncmp(line, "print", 5))PrintBoard(&pos);
	else if (!strncmp(line, "stop", 4))info.stop = TRUE;
	else if (!strncmp(line, "quit", 4))exit(0);
}

int main(void) {
	char lineBuffer[8192];
	initializeEngine();
	InitBitboards();
	InitTT(64);
	setbuf(stdout, NULL);
	printf("%s %s\n", NAME, VERSION);
	SetFen(&pos, START_FEN);
	while (fgets(lineBuffer, sizeof lineBuffer, stdin))
		UciCommand(lineBuffer);
	return 0;
}
