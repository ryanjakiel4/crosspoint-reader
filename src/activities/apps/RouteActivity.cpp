#include "RouteActivity.h"

#include <Arduino.h>
#include <esp_random.h>

#include <memory>

#include "fontIds.h"

namespace {
constexpr float MIN_SEP = 0.062f;
const char* MODES[3] = {"Puzzle", "Vs computer", "Pass & play"};
}  // namespace

X3AppActivity::SoftKeys RouteActivity::softKeys() const {
  switch (phase) {
    case Phase::Setup:
      return {"< Change", "Change >", "Prev", "Next", "Start", "Exit"};
    case Phase::Playing:
      return {"Left", "Right", "Up", "Down", "Claim", "Menu"};
    case Phase::Menu:
      return {"", "", "Prev", "Next", "Choose", "Resume"};
    case Phase::Over:
      return {"", "", "", "", "New board", "Menu"};
  }
  return {"", "", "", "", "", ""};
}

const char* RouteActivity::subtitle() const {
  snprintf(subtitleBuf, sizeof subtitleBuf, "%s · %d dots", MODES[static_cast<int>(mode)], dotCount);
  return subtitleBuf;
}

void RouteActivity::fixDotCount() {
  const int maxDots = mode == Mode::Puzzle ? MAX_PUZZLE : MAX_DOTS;
  const int pc = playerCount();
  if (dotCount > maxDots) dotCount = maxDots;
  if (dotCount < 4) dotCount = 4;
  while ((dotCount - 2) % pc != 0) {
    if (dotCount + 1 <= maxDots)
      ++dotCount;
    else
      --dotCount;
  }
}

void RouteActivity::newBoard() {
  axiom::Rng rng(esp_random());
  for (int i = 0; i < dotCount; ++i) {
    bool placed = false;
    for (int attempt = 0; attempt < 400 && !placed; ++attempt) {
      axiom::Pt c{(0.06f + rng.unit() * 0.88f), (0.06f + rng.unit() * 0.88f) * BOARD_H};
      bool ok = true;
      for (int j = 0; j < i; ++j) ok &= dots[j].distance(c) >= MIN_SEP;
      if (ok) {
        dots[i] = c;
        placed = true;
      }
    }
    if (!placed) dots[i] = {((i % 5) + 0.5f) / 5, ((i / 5) + 0.5f) / 4 * BOARD_H};
  }
  start = rng.below(dotCount);
  end = rng.below(dotCount - 1);
  if (end >= start) ++end;
  resetBoard();
}

void RouteActivity::resetBoard() {
  for (int i = 0; i < MAX_DOTS; ++i) owner[i] = -1;
  memset(claimCount, 0, sizeof claimCount);
  historyCount = 0;
  current = 0;
  complete = false;
  winner = -1;
  answerLen = 0;
  message[0] = 0;
  cursor = nearestFree(start);
  phase = Phase::Playing;
  refreshWhole();
  if (isComputer(current)) {
    requestUpdateAndWait();
    claim(computerChoice());
  }
}

int RouteActivity::routeLen(const int p, int8_t* out) const {
  int n = 0;
  if (claimCount[p] == 0) return 0;
  out[n++] = start;
  for (int k = 0; k < claimCount[p]; ++k) out[n++] = claimOrder[p][k];
  if (claimCount[p] == dotsPerPlayer()) out[n++] = end;
  return n;
}

float RouteActivity::routeDistance(const int p) const {
  int8_t r[MAX_DOTS + 2];
  const int n = routeLen(p, r);
  float d = 0;
  for (int i = 1; i < n; ++i) d += dots[r[i - 1]].distance(dots[r[i]]);
  return d;
}

int RouteActivity::freeDots(int* out) const {
  int n = 0;
  for (int i = 0; i < dotCount; ++i) {
    if (i != start && i != end && owner[i] < 0) out[n++] = i;
  }
  return n;
}

int RouteActivity::nearestFree(const int from) const {
  int f[MAX_DOTS];
  const int n = freeDots(f);
  int best = -1;
  float bd = 1e9f;
  for (int i = 0; i < n; ++i) {
    const float d = dots[f[i]].distance(dots[from]);
    if (d < bd) {
      bd = d;
      best = f[i];
    }
  }
  return best < 0 ? start : best;
}

float RouteActivity::estimateRemaining(const int from, const int count, const int* pool, const int poolCount) const {
  // Cheapest insertion from `from` to E through `count` of the pool dots.
  int path[MAX_DOTS + 2] = {from, end};
  int pathLen = 2;
  float total = dots[from].distance(dots[end]);
  bool used[MAX_DOTS] = {};
  for (int k = 0; k < count; ++k) {
    int bestDot = -1, bestPos = -1;
    float bestAdd = 1e9f;
    for (int q = 0; q < poolCount; ++q) {
      const int dot = pool[q];
      if (used[dot]) continue;
      for (int i = 0; i < pathLen - 1; ++i) {
        const float add = dots[path[i]].distance(dots[dot]) + dots[dot].distance(dots[path[i + 1]]) -
                          dots[path[i]].distance(dots[path[i + 1]]);
        if (add < bestAdd) {
          bestAdd = add;
          bestDot = dot;
          bestPos = i + 1;
        }
      }
    }
    if (bestDot < 0) break;
    for (int i = pathLen; i > bestPos; --i) path[i] = path[i - 1];
    path[bestPos] = bestDot;
    ++pathLen;
    used[bestDot] = true;
    total += bestAdd;
  }
  return total;
}

int RouteActivity::computerChoice() const {
  int f[MAX_DOTS];
  const int n = freeDots(f);
  const int p = current;
  const int last = claimCount[p] ? claimOrder[p][claimCount[p] - 1] : start;
  const int stillNeeded = dotsPerPlayer() - claimCount[p];
  int best = f[0];
  float bestScore = 1e9f;
  for (int i = 0; i < n; ++i) {
    const int dot = f[i];
    const float step = dots[last].distance(dots[dot]);
    float score;
    if (stillNeeded == 1) {
      score = step + dots[dot].distance(dots[end]);
    } else {
      int pool[MAX_DOTS], pn = 0;
      for (int j = 0; j < n; ++j) {
        if (f[j] != dot) pool[pn++] = f[j];
      }
      score = step + 0.5f * estimateRemaining(dot, stillNeeded - 1, pool, pn);
    }
    if (score < bestScore - 1e-6f) {
      bestScore = score;
      best = dot;
    }
  }
  return best;
}

void RouteActivity::solvePuzzle() {
  // Held–Karp over the middle dots (m ≤ 8 on this hardware: 256 × 8 floats).
  int middle[MAX_DOTS], m = 0;
  for (int i = 0; i < dotCount; ++i) {
    if (i != start && i != end) middle[m++] = i;
  }
  const int full = 1 << m;
  std::unique_ptr<float[]> cost(new (std::nothrow) float[full * m]);
  std::unique_ptr<int8_t[]> parent(new (std::nothrow) int8_t[full * m]);
  if (!cost || !parent) {
    answerLen = 0;
    return;
  }
  for (int i = 0; i < full * m; ++i) {
    cost[i] = 1e9f;
    parent[i] = -1;
  }
  for (int i = 0; i < m; ++i) cost[(1 << i) * m + i] = dots[start].distance(dots[middle[i]]);
  for (int mask = 1; mask < full; ++mask) {
    for (int last = 0; last < m; ++last) {
      if (!(mask & (1 << last))) continue;
      const int prevMask = mask ^ (1 << last);
      if (!prevMask) continue;
      float best = 1e9f;
      int8_t bestPrev = -1;
      for (int prev = 0; prev < m; ++prev) {
        if (!(prevMask & (1 << prev))) continue;
        const float c = cost[prevMask * m + prev] + dots[middle[prev]].distance(dots[middle[last]]);
        if (c < best) {
          best = c;
          bestPrev = prev;
        }
      }
      cost[mask * m + last] = best;
      parent[mask * m + last] = bestPrev;
    }
  }
  const int all = full - 1;
  float bestTotal = 1e9f;
  int bestLast = -1;
  for (int last = 0; last < m; ++last) {
    const float c = cost[all * m + last] + dots[middle[last]].distance(dots[end]);
    if (c < bestTotal) {
      bestTotal = c;
      bestLast = last;
    }
  }
  int8_t rev[MAX_DOTS + 2];
  int n = 0;
  rev[n++] = end;
  int mask = all, last = bestLast;
  while (last >= 0) {
    rev[n++] = middle[last];
    const int prev = parent[mask * m + last];
    mask ^= 1 << last;
    last = prev;
  }
  rev[n++] = start;
  answerLen = n;
  for (int i = 0; i < n; ++i) answer[i] = rev[n - 1 - i];
  answerLength = bestTotal;
}

void RouteActivity::claim(const int dot) {
  if (complete || dot < 0 || dot == start || dot == end || owner[dot] >= 0) return;
  owner[dot] = current;
  claimOrder[current][claimCount[current]++] = dot;
  history[historyCount++] = dot;
  if (historyCount == dotCount - 2) {
    complete = true;
    finishGame();
    return;
  }
  current = (current + 1) % playerCount();
  cursor = nearestFree(dot);
  refreshWhole();
  if (isComputer(current)) {
    requestUpdateAndWait();
    claim(computerChoice());
  }
}

void RouteActivity::finishGame() {
  if (mode == Mode::Puzzle) {
    solvePuzzle();
    const float mine = routeDistance(0);
    if (answerLen == 0)
      snprintf(message, sizeof message, "Done: %.3f (no memory to solve)", mine);
    else if (mine - answerLength <= 1e-6f)
      snprintf(message, sizeof message, "Perfect! You found the shortest route.");
    else
      snprintf(message, sizeof message, "Shortest is %.3f: yours is %.1f%% longer", answerLength,
               (mine / answerLength - 1) * 100);
  } else {
    float best = 1e9f;
    int leaders = 0;
    for (int p = 0; p < playerCount(); ++p) {
      const float d = routeDistance(p);
      if (d < best - 1e-6f) {
        best = d;
        winner = p;
        leaders = 1;
      } else if (d - best <= 1e-6f) {
        ++leaders;
      }
    }
    if (leaders > 1) {
      winner = -1;
      snprintf(message, sizeof message, "It's a tie.");
    } else if (winner == 0 && mode == Mode::Computer) {
      snprintf(message, sizeof message, "You win!");
    } else {
      snprintf(message, sizeof message, "%s wins.",
               mode == Mode::Computer ? "The computer"
                                      : (winner == 0   ? "Player 1"
                                         : winner == 1 ? "Player 2"
                                         : winner == 2 ? "Player 3"
                                                       : "Player 4"));
    }
  }
  phase = Phase::Over;
  refreshWhole();
}

void RouteActivity::handleInput() {
  using K = AppInput;
  switch (phase) {
    case Phase::Setup:
      if (keys.pressed(K::B3)) {
        setupRow = (setupRow + 3) % 4;
        refreshWhole();
      }
      if (keys.pressed(K::B4)) {
        setupRow = (setupRow + 1) % 4;
        refreshWhole();
      }
      if (keys.pressed(K::B1) || keys.pressed(K::B2)) {
        const int d = keys.pressed(K::B2) ? 1 : -1;
        if (setupRow == 0) {
          mode = static_cast<Mode>((static_cast<int>(mode) + d + 3) % 3);
          if (mode == Mode::Puzzle && dotCount > MAX_PUZZLE) dotCount = MAX_PUZZLE;
          fixDotCount();
        } else if (setupRow == 1 && mode != Mode::Puzzle) {
          players = 2 + (players - 2 + d + 3) % 3;
          fixDotCount();
        } else if (setupRow == 2) {
          dotCount += d * playerCount();
          fixDotCount();
        } else {
          newBoard();
          return;
        }
        refreshWhole();
      }
      if (keys.released(K::S1)) newBoard();
      if (keys.released(K::S2)) finish();
      break;
    case Phase::Playing: {
      int f[MAX_DOTS], n = freeDots(f);
      int cands[MAX_DOTS], cn = 0;
      for (int i = 0; i < n; ++i) {
        if (f[i] != cursor) cands[cn++] = f[i];
      }
      int next = -1;
      if (keys.pressed(K::B1)) next = axiom::navNext(dots[cursor], axiom::NavDir::Left, dots, cands, cn);
      if (keys.pressed(K::B2)) next = axiom::navNext(dots[cursor], axiom::NavDir::Right, dots, cands, cn);
      if (keys.pressed(K::B3)) next = axiom::navNext(dots[cursor], axiom::NavDir::Up, dots, cands, cn);
      if (keys.pressed(K::B4)) next = axiom::navNext(dots[cursor], axiom::NavDir::Down, dots, cands, cn);
      if (next >= 0) {
        cursor = next;
        refreshWhole();
      }
      if (keys.released(K::S1) && !isComputer(current)) claim(cursor);
      if (keys.released(K::S2)) {
        menuRow = 0;
        phase = Phase::Menu;
        refreshWhole();
      }
      break;
    }
    case Phase::Menu:
      if (keys.repeat(K::B3)) {
        menuRow = (menuRow + MENU_COUNT - 1) % MENU_COUNT;
        refreshWhole();
      }
      if (keys.repeat(K::B4)) {
        menuRow = (menuRow + 1) % MENU_COUNT;
        refreshWhole();
      }
      if (keys.released(K::S2)) {
        phase = complete ? Phase::Over : Phase::Playing;
        refreshWhole();
      }
      if (keys.released(K::S1)) {
        switch (menuRow) {
          case 0:
            phase = complete ? Phase::Over : Phase::Playing;
            refreshWhole();
            break;
          case 1:
            resetBoard();
            break;
          case 2:
            newBoard();
            break;
          case 3:
            phase = Phase::Setup;
            refreshWhole();
            break;
          default:
            finish();
            return;
        }
      }
      break;
    case Phase::Over:
      if (keys.released(K::S1)) newBoard();
      if (keys.released(K::S2)) {
        menuRow = 0;
        phase = Phase::Menu;
        refreshWhole();
      }
      break;
  }
}

int RouteActivity::toX(const float x) const {
  const Rect c = content();
  return c.x + 16 + static_cast<int>(x * (c.width - 32));
}

int RouteActivity::toY(const float y) const {
  const Rect c = content();
  return c.y + 10 + static_cast<int>(y * (c.width - 32));  // same scale on both axes
}

void RouteActivity::draw() {
  const Rect c = content();
  if (phase == Phase::Setup) {
    int y = c.y + 40;
    textCentered(NOTOSANS_18_FONT_ID, Rect{c.x, y, c.width, 40}, "Shortest Route", true, true);
    y += 54;
    textCentered(UI_10_FONT_ID, Rect{c.x, y, c.width, 26}, "Claim dots to build a route from S to E. Shortest wins.");
    y += 50;
    char buf[8];
    drawMenuRow(Rect{c.x + 40, y, c.width - 80, 50}, "Mode", MODES[static_cast<int>(mode)], setupRow == 0);
    y += 60;
    snprintf(buf, sizeof buf, "%d", players);
    drawMenuRow(Rect{c.x + 40, y, c.width - 80, 50}, "Players", mode == Mode::Puzzle ? "-" : buf, setupRow == 1);
    y += 60;
    snprintf(buf, sizeof buf, "%d", dotCount);
    drawMenuRow(Rect{c.x + 40, y, c.width - 80, 50}, "Dots", buf, setupRow == 2);
    y += 60;
    drawMenuRow(Rect{c.x + 40, y, c.width - 80, 50}, "New board", nullptr, setupRow == 3);
    y += 64;
    textCentered(UI_10_FONT_ID, Rect{c.x, y, c.width, 26},
                 mode == Mode::Puzzle ? "Puzzle: up to 10 dots on this device (solver memory)."
                                      : "Everyone gets an equal share of the dots.");
    return;
  }
  // Board frame
  const int bw = c.width - 32, bh = static_cast<int>(BOARD_H * bw);
  renderer.drawRect(c.x + 8, c.y + 2, bw + 16, bh + 16, 2, true);
  const int dotR = 10;
  // Puzzle answer band
  if (answerLen > 1) {
    for (int i = 1; i < answerLen; ++i) {
      renderer.drawLine(toX(dots[answer[i - 1]].x), toY(dots[answer[i - 1]].y), toX(dots[answer[i]].x),
                        toY(dots[answer[i]].y), 14, true);
      renderer.drawLine(toX(dots[answer[i - 1]].x), toY(dots[answer[i - 1]].y), toX(dots[answer[i]].x),
                        toY(dots[answer[i]].y), 8, false);
    }
  }
  for (int p = playerCount() - 1; p >= 0; --p) {
    int8_t r[MAX_DOTS + 2];
    const int n = routeLen(p, r);
    for (int i = 1; i < n; ++i) {
      axiom::playerLine(renderer, toX(dots[r[i - 1]].x), toY(dots[r[i - 1]].y), toX(dots[r[i]].x), toY(dots[r[i]].y), 4,
                        p);
    }
  }
  for (int i = 0; i < dotCount; ++i) {
    const int x = toX(dots[i].x), y = toY(dots[i].y);
    if (i == start || i == end) {
      renderer.fillRoundedRect(x - dotR - 4, y - dotR - 4, 2 * dotR + 8, 2 * dotR + 8, dotR + 4, Color::White);
      renderer.drawRoundedRect(x - dotR - 4, y - dotR - 4, 2 * dotR + 8, 2 * dotR + 8, 3, dotR + 4, true);
      textCentered(UI_12_FONT_ID, Rect{x - 12, y - 12, 24, 24}, i == start ? "S" : "E", true, true);
    } else if (owner[i] >= 0) {
      axiom::playerDot(renderer, x, y, dotR, owner[i]);
    } else {
      axiom::playerDot(renderer, x, y, dotR, 1);
    }
  }
  if (phase == Phase::Playing) axiom::brackets(renderer, toX(dots[cursor].x), toY(dots[cursor].y), dotR + 9);
  // Summaries
  int y = c.y + bh + 26;
  for (int p = 0; p < playerCount(); ++p) {
    char line[64];
    const char* name = mode == Mode::Puzzle     ? "Your route"
                       : mode == Mode::Computer ? (p == 0 ? "You" : "Computer")
                                                : (p == 0   ? "Player 1"
                                                   : p == 1 ? "Player 2"
                                                   : p == 2 ? "Player 3"
                                                            : "Player 4");
    const int left = dotsPerPlayer() - claimCount[p];
    if (claimCount[p] == 0)
      snprintf(line, sizeof line, "%s: no route yet", name);
    else
      snprintf(line, sizeof line, "%s: %.3f (%s)%s", name, routeDistance(p), left == 0 ? "complete" : "in progress",
               complete && winner == p ? " · WINNER" : "");
    axiom::playerLine(renderer, c.x + 16, y + 11, c.x + 56, y + 11, 4, p);
    text(UI_10_FONT_ID, c.x + 66, y, line);
    y += 24;
  }
  const char* status =
      message[0] ? message
      : isComputer(current)
          ? "The computer is thinking…"
          : (mode == Mode::Puzzle
                 ? (historyCount == 0 ? "Start at S: claim the first dot of your route." : "Keep going.")
                 : (current == 0 ? "Your turn." : "Next player's turn."));
  textCentered(UI_10_FONT_ID, Rect{c.x, y + 4, c.width, 26}, status);
  if (phase == Phase::Menu) {
    const char* items[MENU_COUNT] = {"Resume", "Reset board", "New board", "Setup", "Exit to apps"};
    const Rect in = panel(340, 60 + MENU_COUNT * 56, "Shortest Route");
    for (int i = 0; i < MENU_COUNT; ++i)
      drawMenuRow(Rect{in.x, in.y + i * 56, in.width, 48}, items[i], nullptr, i == menuRow);
  }
}
