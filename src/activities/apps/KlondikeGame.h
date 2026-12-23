#pragma once
#include <cstdint>

// Klondike rules in fixed-size storage (no heap), shared by the activity, the save format and the
// host-side winnability solver. Cards are 0..51: suit * 13 + (ace-low value - 1), suits in the
// cards::Suit order (clubs, diamonds, spades, hearts).
namespace klondike {

constexpr int COLS = 7, MAX_COL = 19;

inline int suitOf(const int c) { return c / 13; }
inline int lowOf(const int c) { return c % 13 + 1; }
inline bool redOf(const int c) { return suitOf(c) == 1 || suitOf(c) == 3; }

enum SpotKind : uint8_t { Stock = 0, Waste = 1, Tableau = 2, Foundation = 3 };

struct Spot {
  SpotKind kind = Stock;
  uint8_t col = 0, index = 0;  // tableau: column and first card of the run; foundation: suit
  bool operator==(const Spot& o) const { return kind == o.kind && col == o.col && index == o.index; }
  bool operator!=(const Spot& o) const { return !(*this == o); }
  int order() const {
    switch (kind) {
      case Stock:
        return 0;
      case Waste:
        return 1;
      case Tableau:
        return 10 + col * 40 + index;
      default:
        return 400 + col;
    }
  }
};

struct Target {
  bool foundation = false;
  uint8_t col = 0;
};

struct Move {
  Spot from;
  Target to;
};

struct Game {
  uint8_t stock[24], stockN = 0;    // top = last
  uint8_t waste[24], wasteN = 0;    // top = last
  uint8_t found[4] = {0, 0, 0, 0};  // cards on each foundation
  uint8_t tab[COLS][MAX_COL];
  uint8_t tabN[COLS] = {};
  uint8_t hidden[COLS] = {};  // face-down cards at the bottom of each column
  uint8_t drawCount = 1;
  uint8_t wasteFan = 0;
  uint8_t redeals = 0;
  uint16_t moves = 0;

  static Game deal(uint32_t seed, int drawCount);

  static bool canStack(int card, int target);  // target -1 = empty column
  bool canFound(const int c) const { return found[suitOf(c)] == lowOf(c) - 1; }
  bool isWon() const { return found[0] == 13 && found[1] == 13 && found[2] == 13 && found[3] == 13; }
  bool canAutoComplete() const;
  bool isRun(int c, int i) const;
  // First card of the run at a spot, or -1 when nothing moves from there; count via runLength.
  int firstCard(Spot s) const;
  int runLength(Spot s) const;
  // Legal destinations for the cards at a spot (tableau columns left to right, then the foundation).
  int targets(Spot s, Target* out, int cap) const;
  bool isLegal(const Move& m) const;
  // Places with at least one legal move, plus the stock while it (or the waste) has cards.
  int stops(Spot* out, int cap) const;
  bool apply(const Move& m);
  bool draw();
  bool nextAutoMove(Move& out) const;
  int cardCount() const;
  // Compact text form for saving / hashing: cards as letters, counts as digits.
  int serialize(char* out, int cap) const;
  static bool parse(const char* s, Game& out);
};

// Undo stack on the heap.
class Session {
 public:
  explicit Session(int capacity);
  ~Session();
  Game game;
  bool perform(const Move& m);
  bool draw();
  bool undo();
  int undoCount() const { return count; }
  void reset(const Game& g);
  bool ok() const { return history != nullptr; }

 private:
  Game* history = nullptr;
  int cap = 0, count = 0, start = 0;
  void push();
};

}  // namespace klondike
