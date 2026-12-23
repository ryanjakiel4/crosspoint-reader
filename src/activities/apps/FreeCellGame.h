#pragma once
#include <cstdint>

// FreeCell rules in fixed storage. Cards are 0..51 (suit * 13 + ace-low value - 1). Deals use the
// classic numbered shuffle, so deal numbers match the familiar ones.
namespace freecell {

constexpr int COLS = 8, MAX_COL = 20;

inline int suitOf(const int c) { return c / 13; }
inline int lowOf(const int c) { return c % 13 + 1; }
inline bool redOf(const int c) { return suitOf(c) == 1 || suitOf(c) == 3; }

enum SpotKind : uint8_t { Cell = 0, Tableau = 1, Foundation = 2 };
struct Spot {
  SpotKind kind = Cell;
  uint8_t col = 0, index = 0;
  bool operator==(const Spot& o) const { return kind == o.kind && col == o.col && index == o.index; }
  int order() const { return kind == Cell ? col : (kind == Tableau ? 10 + col * 60 + index : 1000 + col); }
};
enum TargetKind : uint8_t { ToCell = 0, ToTableau = 1, ToFoundation = 2 };
struct Target {
  TargetKind kind = ToCell;
  uint8_t col = 0;
};
struct Move {
  Spot from;
  Target to;
};

struct Game {
  int8_t cells[4] = {-1, -1, -1, -1};
  uint8_t found[4] = {0, 0, 0, 0};
  uint8_t tab[COLS][MAX_COL];
  uint8_t tabN[COLS] = {};
  uint32_t dealNumber = 0;
  uint16_t moves = 0;

  static void deal(uint32_t number, Game& out);
  static bool canStack(int card, int top);
  bool canFound(const int c) const { return found[suitOf(c)] == lowOf(c) - 1; }
  bool isWon() const { return found[0] == 13 && found[1] == 13 && found[2] == 13 && found[3] == 13; }
  int freeCells() const;
  int emptyColumns() const;
  int maxRun(bool toEmpty) const;
  bool isRun(int c, int i) const;
  int runStart(int c) const;
  int firstCard(Spot s) const;  // -1 when nothing moves
  int runLength(Spot s) const;
  bool isLegal(const Move& m) const;
  int targets(Spot s, Target* out, int cap) const;
  int stops(Spot* out, int cap) const;
  bool apply(const Move& m);
  bool isSafe(int card) const;
  bool nextSafeMove(Move& out) const;
  int autoplaySafe();
  bool canAutoComplete() const;
  bool nextAutoMove(Move& out) const;
  int cardCount() const;
  int serialize(char* out, int cap) const;
  static bool parse(const char* s, Game& out);
};

class Session {
 public:
  explicit Session(int capacity);
  ~Session();
  Game game;
  Game* opening = nullptr;
  uint16_t movesMade = 0;
  bool perform(const Move& m);
  bool undo();
  void restart();
  int undoCount() const { return count; }
  void reset(const Game& g);
  bool ok() const { return history != nullptr && opening != nullptr; }

 private:
  Game* history = nullptr;
  int cap = 0, count = 0, start = 0;
  void push();
};

}  // namespace freecell
