#pragma once
#include <cstdint>

// Chess rules and a small alpha-beta engine, ported from the X3 Sim. Board index = rank * 8 +
// file, rank 0 = White's back rank. Pieces 1 P, 2 N, 3 B, 4 R, 5 Q, 6 K; positive White.
namespace chess {

constexpr int8_t P = 1, N = 2, B = 3, R = 4, Q = 5, KING = 6;
constexpr int MATE = 100000;

struct Move {
  uint8_t from = 0, to = 0;
  int8_t promo = 0;
  uint8_t flag = 0;  // 0 normal, 1 double push, 2 en passant, 3 castle K, 4 castle Q
  bool operator==(const Move& o) const { return from == o.from && to == o.to && promo == o.promo && flag == o.flag; }
};

struct Position {
  int8_t b[64];
  int8_t side = 1;
  uint8_t castle = 0xF;
  int8_t ep = -1;
  uint8_t halfmove = 0;
  uint16_t fullmove = 1;

  static void start(Position& out);
  bool attacked(int target, int8_t by) const;
  int kingSquare(int8_t s) const;
  bool inCheck() const { return attacked(kingSquare(side), -side); }
  // Pseudo-legal moves into out (cap); returns the count.
  int pseudoMoves(Move* out, int cap, bool capturesOnly = false) const;
  int legalMoves(Move* out, int cap) const;
  void make(const Move& m);
  bool insufficientMaterial() const;
  uint32_t hash() const;
  // "Nb1-c3", "O-O", "e7-e8=Q" into out.
  void notation(const Move& m, char* out, int cap) const;
};

enum Difficulty : uint8_t { Easy = 0, Medium = 1, Hard = 2 };
// Picks a move for the side to move; false when none. Hard searches within timeLimitMs.
bool bestMove(const Position& p, Difficulty d, uint32_t seed, unsigned long timeLimitMs, Move& out);
extern int lastDepth, lastNodes;

}  // namespace chess
