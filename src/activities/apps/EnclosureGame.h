#pragma once
#include <cstdint>

#include "AxiomCommon.h"

// Enclosure rules, ported from the X3 Sim with fixed-capacity storage so a game fits in a few KB and
// the AI can copy it onto the heap. Lines may not cross, pass through a point or enter a claimed
// area; closing a loop claims the area inside (or, with trianglesOnly, each empty triangle).
class EnclosureGame {
 public:
  static constexpr int MAX_P = 24;
  static constexpr int MAX_E = 80;
  static constexpr int MAX_F = 40;

  struct Face {
    uint8_t owner;
    uint8_t len;
    uint8_t walk[MAX_P];
    float area;
  };

  axiom::Pt points[MAX_P];
  int count = 0;
  bool bonusTurn = true;
  bool trianglesOnly = false;
  float hullArea = 0;
  uint8_t edgeU[MAX_E], edgeV[MAX_E];
  int edgeCount = 0;
  Face faces[MAX_F];
  int faceCount = 0;
  float scores[2] = {0, 0};
  int current = 0;
  bool over = false;
  int winner = -1;  // -1 draw while over
  // History for undo: the edge index each move added and how many faces it claimed.
  uint8_t movePlayer[MAX_E];
  uint8_t moveFaces[MAX_E];
  int moveCount = 0;

  void setup(int n, bool bonus, bool triangles, uint32_t seed);
  float claimedArea() const { return scores[0] + scores[1]; }
  float remainingArea() const { return hullArea - claimedArea() > 0 ? hullArea - claimedArea() : 0; }
  float percent(float a) const { return hullArea > 0 ? 100 * a / hullArea : 0; }
  bool hasEdge(int u, int v) const;
  // Why u-v is not allowed, or nullptr when legal.
  const char* illegalReason(int u, int v) const;
  bool isDead(int id) const;
  int legalTargets(int u, int* out) const;
  // All legal moves as (u,v) pairs into outU/outV; returns the count (capped at cap).
  int legalMoves(uint8_t* outU, uint8_t* outV, int cap) const;
  // Area the current player would claim with u-v. Non-const: adds and removes the edge in place.
  float previewGain(int u, int v);
  // Plays a legal move; returns the area claimed.
  float play(int u, int v);
  bool undo();
  bool endedEarly() const;

 private:
  int neighbourCount(int u) const;
  int nextHalfEdge(int a, int b) const;
  int walkFace(int u, int v, uint8_t* walk) const;
  // Faces the edge u-v (already added) closes; writes into out, returns count (0..2).
  int newFaces(int u, int v, Face* out) const;
  void addEdge(int u, int v);
  void removeLastEdge();
  void checkOver();
  static bool pointInPolygon(const axiom::Pt& p, const axiom::Pt* pts, const uint8_t* walk, int len);
  static float polygonArea(const axiom::Pt* pts, const uint8_t* walk, int len);
};

namespace enclosureai {
// 0 easy (immediate claim, noisy), 1 normal (minus your best reply), 2 hard (bounded two-reply look).
bool choose(const EnclosureGame& game, int difficulty, uint32_t seed, int& outU, int& outV);
}  // namespace enclosureai
