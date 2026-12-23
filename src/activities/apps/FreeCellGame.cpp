#include "FreeCellGame.h"

#include <cstring>
#include <new>

namespace freecell {

void Game::deal(const uint32_t number, Game& g) {
  g = Game{};
  memset(g.tab, 0, sizeof g.tab);
  g.dealNumber = number;
  // The classic LCG shuffle (Windows FreeCell). Card n: rank n/4 (ace first), suit n%4 in the
  // order clubs, diamonds, hearts, spades.
  uint32_t state = number;
  uint8_t cards[52];
  for (int i = 0; i < 52; ++i) cards[i] = 51 - i;
  for (int i = 0; i < 52; ++i) {
    state = (state * 214013u + 2531011u) & 0x7FFFFFFFu;
    const int r = state >> 16;
    const int j = 51 - r % (52 - i);
    const uint8_t t = cards[i];
    cards[i] = cards[j];
    cards[j] = t;
  }
  static const uint8_t SUIT_MAP[4] = {0, 1, 3, 2};  // clubs, diamonds, hearts, spades -> our suit ids
  for (int k = 0; k < 52; ++k) {
    const int c = cards[k];
    const int low = c / 4 + 1;
    const int suit = SUIT_MAP[c % 4];
    g.tab[k % COLS][g.tabN[k % COLS]++] = suit * 13 + low - 1;
  }
}

bool Game::canStack(const int card, const int top) {
  return redOf(top) != redOf(card) && lowOf(top) == lowOf(card) + 1;
}

int Game::freeCells() const {
  int n = 0;
  for (int i = 0; i < 4; ++i) n += cells[i] < 0;
  return n;
}

int Game::emptyColumns() const {
  int n = 0;
  for (int c = 0; c < COLS; ++c) n += tabN[c] == 0;
  return n;
}

int Game::maxRun(const bool toEmpty) const {
  int e = emptyColumns() - (toEmpty ? 1 : 0);
  if (e < 0) e = 0;
  return (1 + freeCells()) << e;
}

bool Game::isRun(const int c, const int i) const {
  if (c < 0 || c >= COLS || i < 0 || i >= tabN[c]) return false;
  for (int k = i; k + 1 < tabN[c]; ++k) {
    if (!canStack(tab[c][k + 1], tab[c][k])) return false;
  }
  return true;
}

int Game::runStart(const int c) const {
  if (tabN[c] == 0) return 0;
  int i = tabN[c] - 1;
  while (i > 0 && canStack(tab[c][i], tab[c][i - 1])) --i;
  return i;
}

int Game::firstCard(const Spot s) const {
  switch (s.kind) {
    case Cell:
      return s.col < 4 ? cells[s.col] : -1;
    case Tableau:
      return isRun(s.col, s.index) ? tab[s.col][s.index] : -1;
    default:
      return -1;
  }
}

int Game::runLength(const Spot s) const {
  if (s.kind == Tableau) return isRun(s.col, s.index) ? tabN[s.col] - s.index : 0;
  return firstCard(s) >= 0 ? 1 : 0;
}

bool Game::isLegal(const Move& m) const {
  const int first = firstCard(m.from);
  if (first < 0) return false;
  const int len = runLength(m.from);
  switch (m.to.kind) {
    case ToCell:
      if (m.from.kind == Cell) return false;
      return len == 1 && freeCells() > 0;
    case ToFoundation:
      return len == 1 && canFound(first);
    default: {
      const int t = m.to.col;
      if (t >= COLS) return false;
      if (m.from.kind == Tableau && m.from.col == t) return false;
      if (tabN[t] + len > MAX_COL) return false;
      if (tabN[t]) return canStack(first, tab[t][tabN[t] - 1]) && len <= maxRun(false);
      return len <= maxRun(true);
    }
  }
}

int Game::targets(const Spot s, Target* out, const int cap) const {
  if (firstCard(s) < 0) return 0;
  int n = 0;
  bool sawEmpty = false;
  for (int t = 0; t < COLS && n < cap; ++t) {
    if (tabN[t] == 0) {
      if (sawEmpty) continue;
      sawEmpty = true;
      if (s.kind == Tableau && s.index == 0) continue;
    }
    const Move m{s, Target{ToTableau, static_cast<uint8_t>(t)}};
    if (isLegal(m)) out[n++] = m.to;
  }
  if (n < cap && isLegal(Move{s, Target{ToCell, 0}})) out[n++] = Target{ToCell, 0};
  if (n < cap && isLegal(Move{s, Target{ToFoundation, 0}})) out[n++] = Target{ToFoundation, 0};
  return n;
}

int Game::stops(Spot* out, const int cap) const {
  int n = 0;
  Target t[12];
  for (int i = 0; i < 4 && n < cap; ++i) {
    const Spot s{Cell, static_cast<uint8_t>(i), 0};
    if (targets(s, t, 12)) out[n++] = s;
  }
  for (int c = 0; c < COLS; ++c) {
    if (tabN[c] == 0) continue;
    for (int i = runStart(c); i < tabN[c] && n < cap; ++i) {
      const Spot s{Tableau, static_cast<uint8_t>(c), static_cast<uint8_t>(i)};
      if (targets(s, t, 12)) out[n++] = s;
    }
  }
  return n;
}

bool Game::apply(const Move& m) {
  if (!isLegal(m)) return false;
  uint8_t moving[MAX_COL];
  int len = 0;
  if (m.from.kind == Cell) {
    moving[len++] = cells[m.from.col];
    cells[m.from.col] = -1;
  } else {
    const int c = m.from.col, i = m.from.index;
    for (int k = i; k < tabN[c]; ++k) moving[len++] = tab[c][k];
    tabN[c] = i;
  }
  switch (m.to.kind) {
    case ToCell:
      for (int i = 0; i < 4; ++i) {
        if (cells[i] < 0) {
          cells[i] = moving[0];
          break;
        }
      }
      break;
    case ToFoundation:
      ++found[suitOf(moving[0])];
      break;
    default:
      for (int k = 0; k < len; ++k) tab[m.to.col][tabN[m.to.col]++] = moving[k];
      break;
  }
  ++moves;
  return true;
}

bool Game::isSafe(const int card) const {
  if (!canFound(card)) return false;
  if (lowOf(card) <= 2) return true;
  const int o1 = redOf(card) ? 0 : 1, o2 = redOf(card) ? 2 : 3;
  return found[o1] >= lowOf(card) - 1 && found[o2] >= lowOf(card) - 1;
}

bool Game::nextSafeMove(Move& out) const {
  for (int i = 0; i < 4; ++i) {
    if (cells[i] >= 0 && isSafe(cells[i])) {
      out = Move{Spot{Cell, static_cast<uint8_t>(i), 0}, Target{ToFoundation, 0}};
      return true;
    }
  }
  for (int c = 0; c < COLS; ++c) {
    if (tabN[c] && isSafe(tab[c][tabN[c] - 1])) {
      out = Move{Spot{Tableau, static_cast<uint8_t>(c), static_cast<uint8_t>(tabN[c] - 1)}, Target{ToFoundation, 0}};
      return true;
    }
  }
  return false;
}

int Game::autoplaySafe() {
  int n = 0;
  Move m;
  while (nextSafeMove(m)) {
    apply(m);
    --moves;
    ++n;
  }
  return n;
}

bool Game::canAutoComplete() const {
  if (isWon()) return false;
  for (int c = 0; c < COLS; ++c) {
    for (int i = 0; i + 1 < tabN[c]; ++i) {
      if (lowOf(tab[c][i]) < lowOf(tab[c][i + 1])) return false;
    }
  }
  return true;
}

bool Game::nextAutoMove(Move& out) const {
  int bestLow = 99;
  bool any = false;
  auto consider = [&](const Spot s, const int card) {
    if (card < 0 || !canFound(card) || lowOf(card) >= bestLow) return;
    bestLow = lowOf(card);
    out = Move{s, Target{ToFoundation, 0}};
    any = true;
  };
  for (int i = 0; i < 4; ++i) consider(Spot{Cell, static_cast<uint8_t>(i), 0}, cells[i]);
  for (int c = 0; c < COLS; ++c) {
    if (tabN[c])
      consider(Spot{Tableau, static_cast<uint8_t>(c), static_cast<uint8_t>(tabN[c] - 1)}, tab[c][tabN[c] - 1]);
  }
  return any;
}

int Game::cardCount() const {
  int n = found[0] + found[1] + found[2] + found[3];
  for (int i = 0; i < 4; ++i) n += cells[i] >= 0;
  for (int c = 0; c < COLS; ++c) n += tabN[c];
  return n;
}

namespace {
char letter(const int card) { return card < 26 ? 'A' + card : 'a' + card - 26; }
int fromLetter(const char ch) {
  if (ch >= 'A' && ch <= 'Z') return ch - 'A';
  if (ch >= 'a' && ch <= 'z') return ch - 'a' + 26;
  return -1;
}
}  // namespace

// f<deal>|<cells 4 chars, . empty>|<found 4>|<col>x8|<moves>
int Game::serialize(char* out, const int cap) const {
  int n = 0;
  auto put = [&](const char ch) {
    if (n + 1 < cap) out[n++] = ch;
  };
  auto putNum = [&](unsigned long v) {
    char buf[12];
    int k = 0;
    do {
      buf[k++] = '0' + v % 10;
      v /= 10;
    } while (v);
    while (k) put(buf[--k]);
  };
  put('f');
  putNum(dealNumber);
  put('|');
  for (int i = 0; i < 4; ++i) put(cells[i] < 0 ? '.' : letter(cells[i]));
  put('|');
  for (int f = 0; f < 4; ++f) put('A' + found[f]);
  for (int c = 0; c < COLS; ++c) {
    put('|');
    for (int i = 0; i < tabN[c]; ++i) put(letter(tab[c][i]));
  }
  put('|');
  putNum(moves);
  out[n] = 0;
  return n;
}

bool Game::parse(const char* s, Game& g) {
  g = Game{};
  memset(g.tab, 0, sizeof g.tab);
  if (*s++ != 'f') return false;
  uint32_t dn = 0;
  while (*s >= '0' && *s <= '9') dn = dn * 10 + (*s++ - '0');
  g.dealNumber = dn;
  if (*s++ != '|') return false;
  for (int i = 0; i < 4; ++i) {
    const char ch = *s++;
    g.cells[i] = ch == '.' ? -1 : fromLetter(ch);
    if (ch != '.' && g.cells[i] < 0) return false;
  }
  if (*s++ != '|') return false;
  for (int f = 0; f < 4; ++f) {
    g.found[f] = *s++ - 'A';
    if (g.found[f] > 13) return false;
  }
  for (int c = 0; c < COLS; ++c) {
    if (*s++ != '|') return false;
    while (*s && *s != '|') {
      const int card = fromLetter(*s++);
      if (card < 0 || g.tabN[c] >= MAX_COL) return false;
      g.tab[c][g.tabN[c]++] = card;
    }
  }
  if (*s++ != '|') return false;
  int mv = 0;
  while (*s >= '0' && *s <= '9') mv = mv * 10 + (*s++ - '0');
  g.moves = mv;
  return g.cardCount() == 52;
}

// ---- Session ----

Session::Session(const int capacity) : cap(capacity) {
  history = new (std::nothrow) Game[capacity];
  opening = new (std::nothrow) Game;
  memset(&game, 0, sizeof game);
}

Session::~Session() {
  delete[] history;
  delete opening;
}

void Session::reset(const Game& g) {
  game = g;
  game.autoplaySafe();
  if (opening) *opening = game;
  count = start = 0;
  movesMade = 0;
}

void Session::push() {
  if (!history) return;
  if (count < cap) {
    history[(start + count) % cap] = game;
    ++count;
  } else {
    history[start] = game;
    start = (start + 1) % cap;
  }
}

bool Session::perform(const Move& m) {
  if (!game.isLegal(m)) return false;
  push();
  game.apply(m);
  game.autoplaySafe();
  ++movesMade;
  return true;
}

bool Session::undo() {
  if (count == 0 || !history) return false;
  --count;
  game = history[(start + count) % cap];
  return true;
}

void Session::restart() {
  if (opening) game = *opening;
  count = start = 0;
}

}  // namespace freecell
