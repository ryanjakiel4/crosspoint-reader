// Host tool: finds Klondike and Spider deal numbers that can be won, and writes them as the
// SolitaireDeals.cpp tables the firmware's "Winning deals only" option draws from.
//
//   clang++ -std=c++20 -O2 -I<stub dir with GfxRenderer.h> -Isrc/activities/apps \
//     tools/x3apps/solitaire_deals.cpp src/activities/apps/KlondikeGame.cpp \
//     src/activities/apps/SpiderGame.cpp -o solitaire_deals && ./solitaire_deals >
//     src/activities/apps/SolitaireDeals.cpp
//
// Klondike: depth-first search with a visited set and a node budget per deal (both draw modes).
// Spider: randomised playouts of the hint policy; a deal counts once any playout wins.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <unordered_set>
#include <vector>

#include "KlondikeGame.h"
#include "SpiderGame.h"

namespace {

// ---- Klondike ----

std::string keyOf(const klondike::Game& g) {
  char buf[200];
  g.serialize(buf, sizeof buf);
  std::string s(buf);
  // Drop the trailing fan/redeals/moves counters: they do not change what is possible.
  int bars = 0;
  for (size_t i = s.size(); i-- > 0;) {
    if (s[i] == '|' && ++bars == 3) {
      s.resize(i);
      break;
    }
  }
  return s;
}

struct KSolver {
  std::unordered_set<std::string> seen;
  long nodes = 0, budget = 0;
  bool won = false;

  bool safeFoundation(const klondike::Game& g, const int card) {
    // A card may always go up when both opposite-colour cards one rank lower are already up.
    const int low = klondike::lowOf(card);
    if (low <= 2) return true;
    const int s = klondike::suitOf(card);
    const int o1 = klondike::redOf(card) ? 0 : 1, o2 = klondike::redOf(card) ? 2 : 3;
    (void)s;
    return g.found[o1] >= low - 1 && g.found[o2] >= low - 1;
  }

  bool dfs(const klondike::Game& g, const int depth) {
    if (g.isWon()) return true;
    if (++nodes > budget || depth > 400) return false;
    if (!seen.insert(keyOf(g)).second) return false;

    using namespace klondike;
    // Forced safe foundation moves first.
    {
      Move m;
      bool forced = false;
      Spot sp[60];
      const int ns = g.stops(sp, 60);
      for (int i = 0; i < ns && !forced; ++i) {
        if (sp[i].kind == Stock || sp[i].kind == Foundation) continue;
        if (g.runLength(sp[i]) != 1) continue;
        const int card = g.firstCard(sp[i]);
        if (g.canFound(card) && safeFoundation(g, card)) {
          m = Move{sp[i], Target{true, 0}};
          forced = true;
        }
      }
      if (forced) {
        Game h = g;
        h.apply(m);
        return dfs(h, depth + 1);
      }
    }
    struct Cand {
      Move m;
      int prio;
      bool draw;
    };
    std::vector<Cand> cands;
    Spot sp[60];
    const int ns = g.stops(sp, 60);
    for (int i = 0; i < ns; ++i) {
      const Spot s = sp[i];
      if (s.kind == Stock) continue;
      Target t[8];
      const int nt = g.targets(s, t, 8);
      for (int k = 0; k < nt; ++k) {
        int prio = 50;
        if (t[k].foundation) {
          prio = 10;
        } else if (s.kind == Tableau) {
          if (s.index == g.hidden[s.col] && g.hidden[s.col] > 0) {
            prio = 5;  // uncovers a face-down card
          } else if (s.index == 0) {
            prio = 80;  // moving a whole column: rarely useful
          } else {
            prio = 40;
          }
        } else if (s.kind == Waste) {
          prio = 20;
        } else if (s.kind == Foundation) {
          prio = 90;
        }
        cands.push_back(Cand{Move{s, t[k]}, prio, false});
      }
    }
    if (g.stockN || g.wasteN) cands.push_back(Cand{Move{}, 60, true});
    std::stable_sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.prio < b.prio; });
    for (const Cand& c : cands) {
      Game h = g;
      if (c.draw) {
        h.draw();
      } else {
        h.apply(c.m);
      }
      if (dfs(h, depth + 1)) return true;
      if (nodes > budget) return false;
    }
    return false;
  }
};

bool klondikeWinnable(const uint32_t seed, const int drawCount, const long budget) {
  KSolver s;
  s.budget = budget;
  return s.dfs(klondike::Game::deal(seed, drawCount), 0);
}

// ---- Spider ----

bool spiderPlayout(spider::Game g, std::mt19937& rng, const int maxActions) {
  std::vector<std::string> seen;
  for (int a = 0; a < maxActions; ++a) {
    if (g.isWon()) return true;
    spider::Move ms[48];
    const int n = g.allMoves(ms, 48);
    // Rate every move with the one-move lookahead the hint uses, keep the ones worth making.
    struct Cand {
      spider::Move m;
      int v;
    };
    std::vector<Cand> good;
    for (int i = 0; i < n; ++i) {
      const int r = g.rate(ms[i]);
      if (r <= -30) continue;
      spider::Game h = g;
      h.apply(ms[i]);
      int v = r + (h.completedN - g.completedN) * 300;
      if (r < 150) {
        spider::Move next[48];
        const int nn = h.allMoves(next, 48);
        int best = -1 << 20;
        for (int k = 0; k < nn; ++k) best = std::max(best, h.rate(next[k]));
        if (best > 0) v += best / 2;
      }
      if (v > 0) good.push_back(Cand{ms[i], v});
    }
    if (!good.empty()) {
      std::sort(good.begin(), good.end(), [](const Cand& a, const Cand& b) { return a.v > b.v; });
      // Mostly the best move, sometimes one of the next few, so playouts differ.
      size_t pick = 0;
      const int r = rng() % 100;
      if (good.size() > 1 && r < 25) pick = 1;
      if (good.size() > 2 && r < 10) pick = 2;
      if (good.size() > 3 && r < 4) pick = 3;
      g.apply(good[pick].m);
      continue;
    }
    if (g.canDeal()) {
      g.dealRow();
      continue;
    }
    if (g.stockN > 0) {
      // Fill an empty column with the best available move, then deal.
      int fi = -1, fb = -1 << 20;
      for (int i = 0; i < n; ++i) {
        if (g.tabN[ms[i].to] == 0 && g.rate(ms[i]) > fb) {
          fb = g.rate(ms[i]);
          fi = i;
        }
      }
      if (fi >= 0) {
        g.apply(ms[fi]);
        continue;
      }
    }
    // Stuck: try any legal move at random a few times before giving up.
    if (n == 0) return false;
    g.apply(ms[rng() % n]);
  }
  return g.isWon();
}

// Depth-first search over the hint ordering with a visited set and a node budget, for the deals
// the playouts cannot finish (mostly 4 suits).
struct SSolver {
  std::unordered_set<std::string> seen;
  long nodes = 0, budget = 0;

  static std::string keyOf(const spider::Game& g) {
    std::string k;
    k.reserve(130);
    k.push_back('0' + g.stockN / 10);
    for (int c = 0; c < spider::COLS; ++c) {
      k.push_back('0' + g.hidden[c]);
      for (int i = 0; i < g.tabN[c]; ++i) k.push_back('A' + g.tab[c][i] % 52 / 2 + (g.tab[c][i] & 1 ? 26 : 0));
      k.push_back('|');
    }
    return k;
  }

  bool dfs(const spider::Game& g, const int depth) {
    if (g.isWon()) return true;
    if (++nodes > budget || depth > 1500) return false;
    if (!seen.insert(keyOf(g)).second) return false;
    spider::Move ms[48];
    const int n = g.allMoves(ms, 48);
    struct Cand {
      spider::Move m;
      int v;
    };
    std::vector<Cand> cands;
    for (int i = 0; i < n; ++i) {
      const int r = g.rate(ms[i]);
      if (r <= -100) continue;
      cands.push_back(Cand{ms[i], r});
    }
    std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.v > b.v; });
    for (const Cand& c : cands) {
      spider::Game h = g;
      h.apply(c.m);
      if (dfs(h, depth + 1)) return true;
      if (nodes > budget) return false;
    }
    if (g.canDeal()) {
      spider::Game h = g;
      h.dealRow();
      if (dfs(h, depth + 1)) return true;
    }
    return false;
  }
};

bool spiderWinnable(const uint32_t number, const int suits, const int tries, std::mt19937& rng, const long dfsBudget) {
  spider::Game g;
  spider::Game::deal(number, suits, g);
  for (int t = 0; t < tries; ++t) {
    if (spiderPlayout(g, rng, 1500)) return true;
  }
  if (dfsBudget > 0) {
    SSolver s;
    s.budget = dfsBudget;
    if (s.dfs(g, 0)) return true;
  }
  return false;
}

void emit(const char* name, const std::vector<uint32_t>& v) {
  printf("const uint32_t %s[] = {", name);
  for (size_t i = 0; i < v.size(); ++i) printf("%s%u", i ? (i % 12 ? ", " : ",\n    ") : "\n    ", v[i]);
  printf("};\nconst int %s_COUNT = %zu;\n\n", name, v.size());
}

}  // namespace

int main(int argc, char** argv) {
  const int want = argc > 1 ? atoi(argv[1]) : 300;
  const long kBudget = argc > 2 ? atol(argv[2]) : 400000;
  const int spiderTries = argc > 3 ? atoi(argv[3]) : 40;
  const long sBudget = argc > 4 ? atol(argv[4]) : 300000;
  const int want4 = argc > 5 ? atoi(argv[5]) : want;  // 4-suit wins are rare: a smaller target
  std::mt19937 rng(12345);
  std::vector<uint32_t> k1, k3, s1, s2, s4;
  int tried = 0;
  auto t0 = std::chrono::steady_clock::now();
  for (uint32_t seed = 1; (k1.size() < (size_t)want || k3.size() < (size_t)want) && seed < 20000; ++seed) {
    ++tried;
    if (k1.size() < (size_t)want && klondikeWinnable(seed, 1, kBudget)) {
      k1.push_back(seed);
      fprintf(stderr, "FOUND k1 %u\n", seed);
    }
    if (k3.size() < (size_t)want && klondikeWinnable(seed, 3, kBudget)) {
      k3.push_back(seed);
      fprintf(stderr, "FOUND k3 %u\n", seed);
    }
    if (seed % 50 == 0) {
      fprintf(stderr, "klondike seed %u: draw1 %zu draw3 %zu (%.0fs)\n", seed, k1.size(), k3.size(),
              std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
    }
  }
  fprintf(stderr, "klondike: tried %d seeds, draw1 %zu, draw3 %zu\n", tried, k1.size(), k3.size());
  int sTried = 0;
  for (uint32_t n = 1; (s1.size() < (size_t)want || s2.size() < (size_t)want || s4.size() < (size_t)want4) && n < 60000;
       ++n) {
    ++sTried;
    if (s1.size() < (size_t)want && spiderWinnable(n, 1, spiderTries, rng, 0)) {
      s1.push_back(n);
      fprintf(stderr, "FOUND s1 %u\n", n);
    }
    if (s2.size() < (size_t)want && spiderWinnable(n, 2, spiderTries, rng, sBudget / 4)) {
      s2.push_back(n);
      fprintf(stderr, "FOUND s2 %u\n", n);
    }
    if (s4.size() < (size_t)want4 && spiderWinnable(n, 4, spiderTries, rng, sBudget)) {
      s4.push_back(n);
      fprintf(stderr, "FOUND s4 %u\n", n);
    }
    if (n % 25 == 0) {
      fprintf(stderr, "spider deal %u: 1-suit %zu 2-suit %zu 4-suit %zu (%.0fs)\n", n, s1.size(), s2.size(), s4.size(),
              std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
    }
  }
  fprintf(stderr, "spider: tried %d deals, 1-suit %zu, 2-suit %zu, 4-suit %zu\n", sTried, s1.size(), s2.size(),
          s4.size());

  printf("// Generated by tools/x3apps/solitaire_deals.cpp: deal numbers a solver won on the host.\n");
  printf("// Klondike: %d seeds tried, budget %ld nodes. Spider: %d deals tried, %d playouts + %ld-node search each.\n",
         tried, kBudget, sTried, spiderTries, sBudget);
  printf("#include \"SolitaireDeals.h\"\n\n");
  emit("KLONDIKE_DRAW1", k1);
  emit("KLONDIKE_DRAW3", k3);
  emit("SPIDER_1SUIT", s1);
  emit("SPIDER_2SUIT", s2);
  emit("SPIDER_4SUIT", s4);
  return 0;
}
