#include "KlondikeGame.h"

#include <cstring>
#include <new>

#include "AxiomCommon.h"

namespace klondike {

Game Game::deal(const uint32_t seed, const int drawCount) {
  Game g;
  memset(g.tab, 0, sizeof g.tab);
  memset(g.stock, 0, sizeof g.stock);
  memset(g.waste, 0, sizeof g.waste);
  uint8_t deck[52];
  for (int i = 0; i < 52; ++i) deck[i] = i;
  axiom::Rng rng(seed);
  for (int i = 51; i > 0; --i) {
    const int j = rng.below(i + 1);
    const uint8_t t = deck[i];
    deck[i] = deck[j];
    deck[j] = t;
  }
  int k = 51;
  g.drawCount = drawCount == 3 ? 3 : 1;
  for (int row = 0; row < COLS; ++row) {
    for (int col = row; col < COLS; ++col) g.tab[col][g.tabN[col]++] = deck[k--];
  }
  for (int c = 0; c < COLS; ++c) g.hidden[c] = c;
  g.stockN = 0;
  for (int i = 0; i <= k; ++i) g.stock[g.stockN++] = deck[i];
  return g;
}

bool Game::canStack(const int card, const int target) {
  if (target < 0) return lowOf(card) == 13;
  return redOf(target) != redOf(card) && lowOf(target) == lowOf(card) + 1;
}

bool Game::canAutoComplete() const {
  if (stockN || wasteN || isWon()) return false;
  for (int c = 0; c < COLS; ++c) {
    if (hidden[c]) return false;
  }
  return true;
}

bool Game::isRun(const int c, const int i) const {
  if (c < 0 || c >= COLS || i < hidden[c] || i >= tabN[c]) return false;
  for (int k = i; k + 1 < tabN[c]; ++k) {
    if (!canStack(tab[c][k + 1], tab[c][k])) return false;
  }
  return true;
}

int Game::firstCard(const Spot s) const {
  switch (s.kind) {
    case Waste:
      return wasteN ? waste[wasteN - 1] : -1;
    case Tableau:
      return isRun(s.col, s.index) ? tab[s.col][s.index] : -1;
    case Foundation:
      return found[s.col] ? s.col * 13 + found[s.col] - 1 : -1;
    default:
      return -1;
  }
}

int Game::runLength(const Spot s) const {
  if (s.kind == Tableau) return isRun(s.col, s.index) ? tabN[s.col] - s.index : 0;
  return firstCard(s) >= 0 ? 1 : 0;
}

int Game::targets(const Spot s, Target* out, const int cap) const {
  const int first = firstCard(s);
  if (first < 0) return 0;
  const int len = runLength(s);
  int n = 0;
  for (int c = 0; c < COLS && n < cap; ++c) {
    if (s.kind == Tableau) {
      if (s.col == c) continue;
      if (s.index == 0 && tabN[c] == 0) continue;  // king already at the base
    }
    const int topCard = tabN[c] ? tab[c][tabN[c] - 1] : -1;
    if (canStack(first, topCard)) out[n++] = Target{false, static_cast<uint8_t>(c)};
  }
  if (len == 1 && canFound(first) && s.kind != Foundation && n < cap) out[n++] = Target{true, 0};
  return n;
}

bool Game::isLegal(const Move& m) const {
  Target t[8];
  const int n = targets(m.from, t, 8);
  for (int i = 0; i < n; ++i) {
    if (t[i].foundation == m.to.foundation && (t[i].foundation || t[i].col == m.to.col)) return true;
  }
  return false;
}

int Game::stops(Spot* out, const int cap) const {
  int n = 0;
  Target t[8];
  if ((stockN || wasteN) && n < cap) out[n++] = Spot{Stock, 0, 0};
  if (targets(Spot{Waste, 0, 0}, t, 8) && n < cap) out[n++] = Spot{Waste, 0, 0};
  for (int c = 0; c < COLS; ++c) {
    for (int i = hidden[c]; i < tabN[c] && n < cap; ++i) {
      const Spot s{Tableau, static_cast<uint8_t>(c), static_cast<uint8_t>(i)};
      if (targets(s, t, 8)) out[n++] = s;
    }
  }
  for (int f = 0; f < 4 && n < cap; ++f) {
    const Spot s{Foundation, static_cast<uint8_t>(f), 0};
    if (targets(s, t, 8)) out[n++] = s;
  }
  return n;
}

bool Game::apply(const Move& m) {
  if (!isLegal(m)) return false;
  uint8_t moving[MAX_COL];
  int len = 0;
  switch (m.from.kind) {
    case Waste:
      moving[len++] = waste[--wasteN];
      wasteFan = wasteN == 0 ? 0 : (wasteFan > 1 ? wasteFan - 1 : 1);
      break;
    case Tableau: {
      const int c = m.from.col, i = m.from.index;
      for (int k = i; k < tabN[c]; ++k) moving[len++] = tab[c][k];
      tabN[c] = i;
      if (hidden[c] > 0 && hidden[c] >= tabN[c]) hidden[c] = tabN[c] - 1;
      break;
    }
    case Foundation:
      moving[len++] = m.from.col * 13 + found[m.from.col] - 1;
      --found[m.from.col];
      break;
    default:
      return false;
  }
  if (m.to.foundation) {
    ++found[suitOf(moving[0])];
  } else {
    for (int k = 0; k < len; ++k) tab[m.to.col][tabN[m.to.col]++] = moving[k];
  }
  ++moves;
  return true;
}

bool Game::draw() {
  if (stockN == 0) {
    if (wasteN == 0) return false;
    for (int i = 0; i < wasteN; ++i) stock[i] = waste[wasteN - 1 - i];
    stockN = wasteN;
    wasteN = 0;
    wasteFan = 0;
    ++redeals;
    ++moves;
    return true;
  }
  const int n = drawCount < stockN ? drawCount : stockN;
  for (int i = 0; i < n; ++i) waste[wasteN++] = stock[--stockN];
  wasteFan = drawCount == 3 ? n : 1;
  ++moves;
  return true;
}

bool Game::nextAutoMove(Move& out) const {
  int bestLow = 99;
  bool any = false;
  auto consider = [&](const Spot s, const int card) {
    if (card < 0 || !canFound(card)) return;
    if (lowOf(card) < bestLow) {
      bestLow = lowOf(card);
      out = Move{s, Target{true, 0}};
      any = true;
    }
  };
  consider(Spot{Waste, 0, 0}, wasteN ? waste[wasteN - 1] : -1);
  for (int c = 0; c < COLS; ++c) {
    if (tabN[c])
      consider(Spot{Tableau, static_cast<uint8_t>(c), static_cast<uint8_t>(tabN[c] - 1)}, tab[c][tabN[c] - 1]);
  }
  return any;
}

int Game::cardCount() const {
  int n = stockN + wasteN + found[0] + found[1] + found[2] + found[3];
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

// d<draw>|<stock>|<waste>|<f0><f1><f2><f3>|<hidden><col>|...x7|<fan>|<redeals>|<moves>
int Game::serialize(char* out, const int cap) const {
  int n = 0;
  auto put = [&](const char ch) {
    if (n + 1 < cap) out[n++] = ch;
  };
  auto putNum = [&](int v) {
    char buf[8];
    int k = 0;
    do {
      buf[k++] = '0' + v % 10;
      v /= 10;
    } while (v);
    while (k) put(buf[--k]);
  };
  put('d');
  putNum(drawCount);
  put('|');
  for (int i = 0; i < stockN; ++i) put(letter(stock[i]));
  put('|');
  for (int i = 0; i < wasteN; ++i) put(letter(waste[i]));
  put('|');
  for (int f = 0; f < 4; ++f) put('A' + found[f]);
  for (int c = 0; c < COLS; ++c) {
    put('|');
    put('A' + hidden[c]);
    for (int i = 0; i < tabN[c]; ++i) put(letter(tab[c][i]));
  }
  put('|');
  putNum(wasteFan);
  put('|');
  putNum(redeals);
  put('|');
  putNum(moves);
  out[n] = 0;
  return n;
}

bool Game::parse(const char* s, Game& g) {
  g = Game{};
  memset(g.tab, 0, sizeof g.tab);
  if (*s++ != 'd') return false;
  g.drawCount = *s++ - '0';
  if (g.drawCount != 1 && g.drawCount != 3) return false;
  if (*s++ != '|') return false;
  while (*s && *s != '|') {
    const int c = fromLetter(*s++);
    if (c < 0 || g.stockN >= 24) return false;
    g.stock[g.stockN++] = c;
  }
  if (*s++ != '|') return false;
  while (*s && *s != '|') {
    const int c = fromLetter(*s++);
    if (c < 0 || g.wasteN >= 24) return false;
    g.waste[g.wasteN++] = c;
  }
  if (*s++ != '|') return false;
  for (int f = 0; f < 4; ++f) {
    g.found[f] = *s++ - 'A';
    if (g.found[f] > 13) return false;
  }
  for (int c = 0; c < COLS; ++c) {
    if (*s++ != '|') return false;
    g.hidden[c] = *s++ - 'A';
    while (*s && *s != '|') {
      const int card = fromLetter(*s++);
      if (card < 0 || g.tabN[c] >= MAX_COL) return false;
      g.tab[c][g.tabN[c]++] = card;
    }
    if (g.hidden[c] > g.tabN[c]) return false;
  }
  if (*s++ != '|') return false;
  int v[3] = {0, 0, 0};
  for (int k = 0; k < 3; ++k) {
    while (*s >= '0' && *s <= '9') v[k] = v[k] * 10 + (*s++ - '0');
    if (k < 2 && *s++ != '|') return false;
  }
  g.wasteFan = v[0];
  g.redeals = v[1];
  g.moves = v[2];
  return g.cardCount() == 52;
}

// ---- Session ----

Session::Session(const int capacity) : cap(capacity) {
  history = new (std::nothrow) Game[capacity];
  memset(&game, 0, sizeof game);
}

Session::~Session() { delete[] history; }

void Session::reset(const Game& g) {
  game = g;
  count = start = 0;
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
  return true;
}

bool Session::draw() {
  if (game.stockN == 0 && game.wasteN == 0) return false;
  push();
  game.draw();
  return true;
}

bool Session::undo() {
  if (count == 0 || !history) return false;
  --count;
  game = history[(start + count) % cap];
  return true;
}

}  // namespace klondike
