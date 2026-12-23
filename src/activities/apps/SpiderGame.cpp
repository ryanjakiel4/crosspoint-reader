#include "SpiderGame.h"

#include <cstring>
#include <new>

#include "AxiomCommon.h"

namespace spider {

void Game::deal(const uint32_t number, const int suits, Game& g) {
  g = Game{};
  memset(g.tab, 0, sizeof g.tab);
  memset(g.stock, 0, sizeof g.stock);
  memset(g.completed, 0, sizeof g.completed);
  g.suitCount = suits == 4 ? 4 : (suits == 2 ? 2 : 1);
  g.dealNumber = number;
  // Suit blocks: 1 suit = spades x8, 2 = spades + hearts x4, 4 = all x2.
  const int suitList[4] = {2, 3, 0, 1};
  uint8_t deck[104];
  int k = 0;
  for (int si = 0; si < g.suitCount; ++si) {
    for (int rep = 0; rep < 8 / g.suitCount; ++rep) {
      for (int low = 1; low <= 13; ++low) deck[k++] = suitList[si] * 13 + low - 1;
    }
  }
  axiom::Rng rng(number * 2654435761u + g.suitCount);
  for (int i = 103; i > 0; --i) {
    const int j = rng.below(i + 1);
    const uint8_t t = deck[i];
    deck[i] = deck[j];
    deck[j] = t;
  }
  k = 103;
  for (int c = 0; c < COLS; ++c) {
    const int n = c < 4 ? 6 : 5;
    for (int i = 0; i < n; ++i) g.tab[c][g.tabN[c]++] = deck[k--];
    g.hidden[c] = n - 1;
  }
  g.stockN = 0;
  for (int i = 0; i <= k; ++i) g.stock[g.stockN++] = deck[i];
}

bool Game::hasEmptyColumn() const {
  for (int c = 0; c < COLS; ++c) {
    if (tabN[c] == 0) return true;
  }
  return false;
}

bool Game::isRun(const int c, const int i) const {
  if (c < 0 || c >= COLS || i < hidden[c] || i >= tabN[c]) return false;
  for (int k = i; k + 1 < tabN[c]; ++k) {
    if (!follows(tab[c][k + 1], tab[c][k])) return false;
  }
  return true;
}

int Game::runStart(const int c) const {
  if (tabN[c] == 0) return 0;
  int i = tabN[c] - 1;
  while (i - 1 >= hidden[c] && follows(tab[c][i], tab[c][i - 1])) --i;
  return i;
}

bool Game::canMove(const Move& m) const {
  if (m.to == m.col || m.to >= COLS || !isRun(m.col, m.index)) return false;
  if (tabN[m.to] + (tabN[m.col] - m.index) > MAX_COL) return false;
  if (tabN[m.to] == 0) return true;
  return lowOf(tab[m.to][tabN[m.to] - 1]) == lowOf(tab[m.col][m.index]) + 1;
}

int Game::targets(const int c, const int i, uint8_t* out, const int cap) const {
  if (!isRun(c, i)) return 0;
  const int first = tab[c][i];
  uint8_t same[COLS], other[COLS];
  int ns = 0, no = 0, empty = -1;
  for (int t = 0; t < COLS; ++t) {
    if (t == c) continue;
    if (tabN[t]) {
      const int topCard = tab[t][tabN[t] - 1];
      if (lowOf(topCard) == lowOf(first) + 1 && tabN[t] + (tabN[c] - i) <= MAX_COL) {
        if (suitOf(topCard) == suitOf(first)) {
          same[ns++] = t;
        } else {
          other[no++] = t;
        }
      }
    } else if (empty < 0 && i > 0) {
      empty = t;
    }
  }
  int n = 0;
  for (int k = 0; k < ns && n < cap; ++k) out[n++] = same[k];
  for (int k = 0; k < no && n < cap; ++k) out[n++] = other[k];
  if (empty >= 0 && n < cap) out[n++] = empty;
  return n;
}

int Game::allMoves(Move* out, const int cap) const {
  int n = 0;
  for (int c = 0; c < COLS; ++c) {
    if (tabN[c] == 0) continue;
    for (int i = runStart(c); i < tabN[c]; ++i) {
      uint8_t t[COLS];
      const int nt = targets(c, i, t, COLS);
      for (int k = 0; k < nt && n < cap; ++k) out[n++] = Move{static_cast<uint8_t>(c), static_cast<uint8_t>(i), t[k]};
    }
  }
  return n;
}

void Game::flip(const int c) {
  if (hidden[c] > 0 && hidden[c] >= tabN[c]) hidden[c] = tabN[c] - 1;
}

bool Game::apply(const Move& m) {
  if (!canMove(m)) return false;
  const int len = tabN[m.col] - m.index;
  for (int k = 0; k < len; ++k) tab[m.to][tabN[m.to]++] = tab[m.col][m.index + k];
  tabN[m.col] = m.index;
  flip(m.col);
  ++moves;
  --score;
  collect(m.to);
  return true;
}

bool Game::dealRow() {
  if (!canDeal()) return false;
  for (int c = 0; c < COLS; ++c) {
    if (tabN[c] < MAX_COL) tab[c][tabN[c]++] = stock[--stockN];
  }
  ++moves;
  --score;
  for (int c = 0; c < COLS; ++c) collect(c);
  return true;
}

bool Game::collect(const int c) {
  const int n = tabN[c];
  if (n < 13 || lowOf(tab[c][n - 13]) != 13 || !isRun(c, n - 13)) return false;
  if (completedN < 8) completed[completedN++] = suitOf(tab[c][n - 13]);
  tabN[c] = n - 13;
  flip(c);
  score += 100;
  return true;
}

int Game::rate(const Move& m) const {
  const int first = tab[m.col][m.index];
  const bool hasTarget = tabN[m.to] > 0;
  const int target = hasTarget ? tab[m.to][tabN[m.to] - 1] : -1;
  int s = 0;
  if (hasTarget) {
    if (suitOf(target) == suitOf(first)) s += 60 + tabN[m.col] - m.index;
  } else {
    s -= 25;
  }
  if (m.index == hidden[m.col] && hidden[m.col] > 0) {
    s += 100;
  } else if (m.index == 0) {
    s += hasTarget ? 40 : -100;
  } else {
    const int below = tab[m.col][m.index - 1];
    if (lowOf(below) == lowOf(first) + 1) {
      if (suitOf(below) == suitOf(first)) {
        s -= 200;
      } else if (!hasTarget || suitOf(target) != suitOf(first)) {
        s -= 40;
      }
    } else {
      s += 5;
    }
  }
  return s;
}

int Game::hint(Move& out) const {
  Move ms[48];
  const int n = allMoves(ms, 48);
  int bestV = -1 << 20;
  int bestI = -1;
  Game* g = new (std::nothrow) Game;
  if (!g) return 0;
  for (int i = 0; i < n; ++i) {
    const int r = rate(ms[i]);
    if (r <= -30) continue;
    *g = *this;
    g->apply(ms[i]);
    int v = r + (g->completedN - completedN) * 300;
    if (r < 150) {
      Move next[48];
      const int nn = g->allMoves(next, 48);
      int bestNext = -1 << 20;
      for (int k = 0; k < nn; ++k) {
        const int rr = g->rate(next[k]);
        if (rr > bestNext) bestNext = rr;
      }
      if (bestNext > 0) v += bestNext / 2;
    }
    if (v > bestV) {
      bestV = v;
      bestI = i;
    }
  }
  delete g;
  if (bestI >= 0 && bestV > 0) {
    out = ms[bestI];
    return 1;
  }
  if (canDeal()) return 2;
  if (stockN > 0) {
    // A column is empty: the best move that fills it.
    int fb = -1 << 20, fi = -1;
    for (int i = 0; i < n; ++i) {
      if (tabN[ms[i].to] == 0 && rate(ms[i]) > fb) {
        fb = rate(ms[i]);
        fi = i;
      }
    }
    if (fi >= 0) {
      out = ms[fi];
      return 1;
    }
  }
  return 0;
}

int Game::cardCount() const {
  int n = stockN + completedN * 13;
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

// s<suits>|<deal>|<stock>|<completed suits>|<hidden><col>x10|<moves>|<score>
int Game::serialize(char* out, const int cap) const {
  int n = 0;
  auto put = [&](const char ch) {
    if (n + 1 < cap) out[n++] = ch;
  };
  auto putNum = [&](long v) {
    if (v < 0) {
      put('-');
      v = -v;
    }
    char buf[12];
    int k = 0;
    do {
      buf[k++] = '0' + v % 10;
      v /= 10;
    } while (v);
    while (k) put(buf[--k]);
  };
  put('s');
  putNum(suitCount);
  put('|');
  putNum(dealNumber);
  put('|');
  for (int i = 0; i < stockN; ++i) put(letter(stock[i]));
  put('|');
  for (int i = 0; i < completedN; ++i) put('0' + completed[i]);
  for (int c = 0; c < COLS; ++c) {
    put('|');
    put('A' + hidden[c]);
    for (int i = 0; i < tabN[c]; ++i) put(letter(tab[c][i]));
  }
  put('|');
  putNum(moves);
  put('|');
  putNum(score);
  out[n] = 0;
  return n;
}

bool Game::parse(const char* s, Game& g) {
  g = Game{};
  memset(g.tab, 0, sizeof g.tab);
  if (*s++ != 's') return false;
  g.suitCount = *s++ - '0';
  if (g.suitCount != 1 && g.suitCount != 2 && g.suitCount != 4) return false;
  if (*s++ != '|') return false;
  uint32_t dn = 0;
  while (*s >= '0' && *s <= '9') dn = dn * 10 + (*s++ - '0');
  g.dealNumber = dn;
  if (*s++ != '|') return false;
  while (*s && *s != '|') {
    const int c = fromLetter(*s++);
    if (c < 0 || g.stockN >= STOCK) return false;
    g.stock[g.stockN++] = c;
  }
  if (*s++ != '|') return false;
  while (*s && *s != '|') {
    const int v = *s++ - '0';
    if (v < 0 || v > 3 || g.completedN >= 8) return false;
    g.completed[g.completedN++] = v;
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
  int mv = 0;
  while (*s >= '0' && *s <= '9') mv = mv * 10 + (*s++ - '0');
  if (*s++ != '|') return false;
  bool neg = false;
  if (*s == '-') {
    neg = true;
    ++s;
  }
  int sc = 0;
  while (*s >= '0' && *s <= '9') sc = sc * 10 + (*s++ - '0');
  g.moves = mv;
  g.score = neg ? -sc : sc;
  return g.cardCount() == 104;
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
  if (opening) *opening = g;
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
  if (!game.canMove(m)) return false;
  push();
  game.apply(m);
  ++movesMade;
  return true;
}

bool Session::deal() {
  if (!game.canDeal()) return false;
  push();
  game.dealRow();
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

bool Session::seenAfter(const Move& m) const {
  if (!history) return false;
  Game* g = new (std::nothrow) Game;
  if (!g) return false;
  *g = game;
  g->apply(m);
  bool seen = false;
  for (int k = 0; k < count && !seen; ++k) {
    const Game& h = history[(start + k) % cap];
    if (h.stockN != g->stockN) continue;
    bool same = true;
    for (int c = 0; c < COLS && same; ++c) {
      if (h.tabN[c] != g->tabN[c] || h.hidden[c] != g->hidden[c] || memcmp(h.tab[c], g->tab[c], h.tabN[c]) != 0)
        same = false;
    }
    seen = same;
  }
  delete g;
  return seen;
}

}  // namespace spider
