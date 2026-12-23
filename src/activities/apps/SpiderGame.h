#pragma once
#include <cstdint>

// Spider rules in fixed-size storage, shared by the activity, the save format and the host-side
// winnability check. Cards are 0..51 (suit * 13 + ace-low value - 1); with 1 or 2 suits the deck
// repeats the spades (and hearts) blocks.
namespace spider {

constexpr int COLS = 10, MAX_COL = 60, STOCK = 50;

inline int suitOf(const int c) { return c / 13; }
inline int lowOf(const int c) { return c % 13 + 1; }
inline bool follows(const int b, const int a) { return suitOf(a) == suitOf(b) && lowOf(a) == lowOf(b) + 1; }

struct Move {
  uint8_t col, index, to;
};

struct Game {
  uint8_t tab[COLS][MAX_COL];
  uint8_t tabN[COLS] = {};
  uint8_t hidden[COLS] = {};
  uint8_t stock[STOCK];
  uint8_t stockN = 0;    // dealt from the end, 10 at a time
  uint8_t completed[8];  // suit of each K-to-A run taken off
  uint8_t completedN = 0;
  uint8_t suitCount = 1;
  uint32_t dealNumber = 0;
  uint16_t moves = 0;
  int16_t score = 500;

  static void deal(uint32_t number, int suits, Game& out);
  bool isWon() const { return completedN == 8; }
  int dealsLeft() const { return stockN / 10; }
  bool hasEmptyColumn() const;
  bool canDeal() const { return stockN > 0 && !hasEmptyColumn(); }
  bool isRun(int c, int i) const;
  int runStart(int c) const;
  bool canMove(const Move& m) const;
  // Legal destination columns for the run at (c, i): same-suit tops, other suits, then one empty.
  int targets(int c, int i, uint8_t* out, int cap) const;
  int allMoves(Move* out, int cap) const;
  bool apply(const Move& m);
  bool dealRow();
  bool collect(int c);
  int rate(const Move& m) const;
  // Best move by rating with one move of lookahead; kind 0 none, 1 move, 2 deal.
  int hint(Move& out) const;
  int cardCount() const;
  int serialize(char* out, int cap) const;
  static bool parse(const char* s, Game& out);
  void flip(int c);
};

class Session {
 public:
  explicit Session(int capacity);
  ~Session();
  Game game;
  Game* opening = nullptr;
  uint16_t movesMade = 0;
  bool perform(const Move& m);
  bool deal();
  bool undo();
  void restart();
  int undoCount() const { return count; }
  void reset(const Game& g);
  bool ok() const { return history != nullptr && opening != nullptr; }
  // The undo stack is also the "seen layouts" list for the hint.
  bool seenAfter(const Move& m) const;

 private:
  Game* history = nullptr;
  int cap = 0, count = 0, start = 0;
  void push();
};

}  // namespace spider
