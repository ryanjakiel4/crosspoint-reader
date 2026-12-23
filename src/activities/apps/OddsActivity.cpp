#include "OddsActivity.h"

#include <Arduino.h>
#include <esp_random.h>

#include <cmath>

#include "AxiomCommon.h"
#include "fontIds.h"

namespace {
const char* MODES[3] = {"Puzzle", "Vs computer", "Pass & play"};
const char* LEVELS[3] = {"Easy", "Normal", "Hard"};
const char* QUESTIONS[5] = {"At least", "Never", "Fewer than", "Exactly", "Mixed"};
const char* RANGES[3] = {"Everyday", "Long shots", "Any"};
constexpr int EVERYDAY[8] = {2, 3, 4, 5, 6, 8, 10, 12};
constexpr int LONG[6] = {20, 25, 30, 40, 50, 100};
constexpr float WOBBLE[3] = {0.4f, 0.55f, 0.2f};

float normalCdf(float t) {
  const float s = t < 0 ? -1 : 1;
  const float xx = std::fabs(t) / 1.41421356f;
  const float k = 1 / (1 + 0.3275911f * xx);
  const float poly =
      ((((1.061405429f * k - 1.453152027f) * k + 1.421413741f) * k - 0.284496736f) * k + 0.254829592f) * k;
  const float erf = 1 - poly * std::exp(-xx * xx);
  return 0.5f * (1 + s * erf);
}
}  // namespace

X3AppActivity::SoftKeys OddsActivity::softKeys() const {
  switch (phase) {
    case Phase::Setup:
      return {"< Change", "Change >", "Prev", "Next", "Start", "Exit"};
    case Phase::Guess:
      return {"-1", "+1", "-10", "+10", "Lock in", "Menu"};
    case Phase::Reveal:
      return {"", "", "", "", "Next round", "Menu"};
    case Phase::Over:
      return {"", "", "", "", "New game", "Menu"};
    case Phase::Menu:
      return {"", "", "Prev", "Next", "Choose", "Resume"};
  }
  return {"", "", "", "", "", ""};
}

const char* OddsActivity::subtitle() const {
  if (phase == Phase::Setup) return "A 1 in X chance, tried Z times";
  snprintf(subtitleBuf, sizeof subtitleBuf, "Round %d of %d", roundNumber, rounds);
  return subtitleBuf;
}

bool OddsActivity::counts(const int k) const {
  switch (kind) {
    case Kind::Never:
      return k == 0;
    case Kind::Fewer:
      return k < y;
    case Kind::Exactly:
      return k == y;
    default:
      return k >= y;
  }
}

float OddsActivity::exactChance(const int ex, const int ez, const Kind ek, const int ey) const {
  const float p = 1.0f / ex, q = 1 - p;
  float pk = std::pow(q, static_cast<float>(ez));
  float sum = 0;
  for (int k = 0; k <= ez; ++k) {
    bool c;
    switch (ek) {
      case Kind::Never:
        c = k == 0;
        break;
      case Kind::Fewer:
        c = k < ey;
        break;
      case Kind::Exactly:
        c = k == ey;
        break;
      default:
        c = k >= ey;
        break;
    }
    if (c) sum += pk;
    pk = pk * (ez - k) * p / ((k + 1) * q);
  }
  return sum < 0 ? 0 : sum > 1 ? 1 : sum;
}

float OddsActivity::logit(float percent) {
  if (percent < 0.1f) percent = 0.1f;
  if (percent > 99.9f) percent = 99.9f;
  const float p = percent / 100;
  return std::log(p / (1 - p));
}

int OddsActivity::score(const float g, const float ans) {
  const int s = static_cast<int>(std::lround(100 - 45 * std::fabs(logit(g) - logit(ans))));
  return s < 0 ? 0 : s;
}

void OddsActivity::newGame() {
  points[0] = points[1] = 0;
  roundNumber = 0;
  startRound();
}

void OddsActivity::startRound() {
  axiom::Rng rng(esp_random());
  ++roundNumber;
  for (int attempt = 0; attempt < 300; ++attempt) {
    int ex;
    if (oddsRange == 0)
      ex = EVERYDAY[rng.below(8)];
    else if (oddsRange == 1)
      ex = LONG[rng.below(6)];
    else
      ex = rng.below(14) < 8 ? EVERYDAY[rng.below(8)] : LONG[rng.below(6)];
    int q = question == 4 ? rng.below(5) : question;  // mixed draws kind 0..4 as Once/Never/AtLeast/Fewer/Exactly
    Kind ek;
    int ey = 1;
    if (question == 4) {
      ek = static_cast<Kind>(q);
    } else {
      ek = q == 0 ? Kind::AtLeast : q == 1 ? Kind::Never : q == 2 ? Kind::Fewer : Kind::Exactly;
    }
    switch (ek) {
      case Kind::AtLeast:
        ey = rng.unit() < 0.35f ? 1 : 2 + rng.below(4);
        if (ey == 1) ek = Kind::Once;
        break;
      case Kind::Fewer:
        ey = 2 + rng.below(4);
        break;
      case Kind::Exactly:
        ey = 1 + rng.below(5);
        break;
      case Kind::Once:
        ey = 1;
        break;
      case Kind::Never:
        ey = 0;
        break;
    }
    const float centre = (ek == Kind::Once || ek == Kind::Never) ? 1 : static_cast<float>(ey);
    const float lo = ek == Kind::Exactly ? 0.5f : 0.15f, hi = ek == Kind::Exactly ? 2 : 3;
    const float mean = centre * std::exp(std::log(lo) + (std::log(hi) - std::log(lo)) * rng.unit());
    const int ez = static_cast<int>(std::lround(mean * ex));
    if (ez < 2 || ez > MAX_TRIES || ez < ey) continue;
    const float a = exactChance(ex, ez, ek, ey);
    if (a < 0.02f || a > 0.98f) continue;
    x = ex;
    z = ez;
    y = ey;
    kind = ek;
    answer = a * 100;
    break;
  }
  // Distribution for the chart.
  const float p = 1.0f / x, q = 1 - p;
  float pk = std::pow(q, static_cast<float>(z));
  for (int k = 0; k <= z; ++k) {
    dist[k] = pk;
    pk = pk * (z - k) * p / ((k + 1) * q);
  }
  guess[0] = guess[1] = -1;
  turn = 0;
  simulated = false;
  value = 50;
  phase = Phase::Guess;
  refreshWhole();
}

float OddsActivity::bellChance(const float sdFactor) const {
  const float p = 1.0f / x;
  const float mean = z * p;
  float sd = std::sqrt(z * p * (1 - p)) * sdFactor;
  if (sd < 0.05f) sd = 0.05f;
  auto between = [&](float lo, float hi) {
    return normalCdf((hi + 0.5f - mean) / sd) - normalCdf((lo - 0.5f - mean) / sd);
  };
  switch (kind) {
    case Kind::Never:
      return between(-1e6f, 0);
    case Kind::Fewer:
      return between(-1e6f, y - 1);
    case Kind::Exactly:
      return between(y, y);
    default:
      return between(y, 1e6f);
  }
}

float OddsActivity::computerChoice() const {
  axiom::Rng rng(esp_random());
  float p;
  if (difficulty == 2) {
    p = answer / 100;
  } else if (difficulty == 1) {
    p = bellChance(1);
  } else {
    const float added = static_cast<float>(z) / x;
    if (kind == Kind::Once)
      p = added < 0.97f ? added : 0.97f;
    else if (kind == Kind::Never)
      p = 1 - added > 0.03f ? 1 - added : 0.03f;
    else
      p = bellChance(kind == Kind::Exactly ? 0.4f : 0.65f);
  }
  if (p < 0.005f) p = 0.005f;
  if (p > 0.995f) p = 0.995f;
  const float u = rng.unit() > 1e-6f ? rng.unit() : 1e-6f;
  const float gauss = std::sqrt(-2 * std::log(u)) * std::cos(6.2831853f * rng.unit());
  const float odds = std::log(p / (1 - p)) + WOBBLE[difficulty] * gauss;
  float percent = 100 / (1 + std::exp(-odds));
  percent = std::round(percent * 10) / 10;
  return percent < 0.5f ? 0.5f : percent > 99.5f ? 99.5f : percent;
}

void OddsActivity::lockIn() {
  guess[turn] = value;
  value = 50;
  if (playerCount() == 2 && turn == 0) {
    if (isComputer(1))
      guess[1] = computerChoice();
    else {
      turn = 1;
      refreshWhole();
      return;
    }
  }
  reveal();
}

void OddsActivity::reveal() {
  for (int p = 0; p < playerCount(); ++p) {
    lastPoints[p] = score(guess[p], answer);
    points[p] += lastPoints[p];
  }
  axiom::Rng rng(esp_random());
  memset(tally, 0, sizeof tally);
  simHits = 0;
  for (int r = 0; r < RUNS; ++r) {
    int hits = 0;
    for (int t = 0; t < z; ++t) hits += rng.below(x) == 0;
    tally[hits]++;
    if (counts(hits)) ++simHits;
  }
  simulated = true;
  phase = roundNumber >= rounds ? Phase::Over : Phase::Reveal;
  refreshWhole();
}

void OddsActivity::handleInput() {
  using K = AppInput;
  switch (phase) {
    case Phase::Setup:
      if (keys.pressed(K::B3)) {
        setupRow = (setupRow + 5) % 6;
        refreshWhole();
      }
      if (keys.pressed(K::B4)) {
        setupRow = (setupRow + 1) % 6;
        refreshWhole();
      }
      if (keys.pressed(K::B1) || keys.pressed(K::B2)) {
        const int d = keys.pressed(K::B2) ? 1 : -1;
        if (setupRow == 0)
          mode = (mode + d + 3) % 3;
        else if (setupRow == 1 && mode == 1)
          difficulty = (difficulty + d + 3) % 3;
        else if (setupRow == 2)
          question = (question + d + 5) % 5;
        else if (setupRow == 3)
          oddsRange = (oddsRange + d + 3) % 3;
        else if (setupRow == 4)
          rounds = rounds == 3 ? (d > 0 ? 5 : 10) : rounds == 5 ? (d > 0 ? 10 : 3) : (d > 0 ? 3 : 5);
        else {
          newGame();
          return;
        }
        refreshWhole();
      }
      if (keys.released(K::S1)) newGame();
      if (keys.released(K::S2)) finish();
      break;
    case Phase::Guess: {
      bool changed = false;
      if (keys.repeat(K::B1)) {
        value = value > 0 ? value - 1 : 0;
        changed = true;
      }
      if (keys.repeat(K::B2)) {
        value = value < 100 ? value + 1 : 100;
        changed = true;
      }
      if (keys.pressed(K::B3)) {
        value = value > 10 ? value - 10 : 0;
        changed = true;
      }
      if (keys.pressed(K::B4)) {
        value = value < 90 ? value + 10 : 100;
        changed = true;
      }
      if (changed) refreshWhole();
      if (keys.released(K::S1)) lockIn();
      if (keys.released(K::S2)) {
        menuRow = 0;
        phase = Phase::Menu;
        refreshWhole();
      }
      break;
    }
    case Phase::Reveal:
      if (keys.released(K::S1)) startRound();
      if (keys.released(K::S2)) {
        menuRow = 0;
        phase = Phase::Menu;
        refreshWhole();
      }
      break;
    case Phase::Over:
      if (keys.released(K::S1)) {
        phase = Phase::Setup;
        refreshWhole();
      }
      if (keys.released(K::S2)) {
        menuRow = 0;
        phase = Phase::Menu;
        refreshWhole();
      }
      break;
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
        phase = simulated ? (roundNumber >= rounds ? Phase::Over : Phase::Reveal) : Phase::Guess;
        refreshWhole();
      }
      if (keys.released(K::S1)) {
        if (menuRow == 0) {
          phase = simulated ? (roundNumber >= rounds ? Phase::Over : Phase::Reveal) : Phase::Guess;
          refreshWhole();
        } else if (menuRow == 1) {
          phase = Phase::Setup;
          refreshWhole();
        } else
          finish();
      }
      break;
  }
}

const char* OddsActivity::thingLabel(char* buf, const size_t n) const {
  if (x == 2)
    snprintf(buf, n, "Heads: 1 in 2");
  else if (x == 6)
    snprintf(buf, n, "A six: 1 in 6");
  else if (x == 20)
    snprintf(buf, n, "A 20: 1 in 20");
  else
    snprintf(buf, n, "The star: 1 in %d", x);
  return buf;
}

void OddsActivity::questionText(char* buf, const size_t n) const {
  const char* act = x == 2 ? "flip a coin" : x == 6 ? "roll a die" : x == 20 ? "roll a 20-sided die" : "spin a spinner";
  const char* one = x == 2 ? "heads" : x == 6 ? "six" : x == 20 ? "20" : "star";
  const char* many = x == 2 ? "heads" : x == 6 ? "sixes" : x == 20 ? "20s" : "stars";
  char outcome[48];
  switch (kind) {
    case Kind::Once:
      snprintf(outcome, sizeof outcome, x == 2 ? "at least one heads" : "at least one %s", one);
      break;
    case Kind::Never:
      snprintf(outcome, sizeof outcome, x == 2 ? "no heads at all" : "no %s at all", many);
      break;
    case Kind::AtLeast:
      snprintf(outcome, sizeof outcome, "at least %d %s", y, many);
      break;
    case Kind::Fewer:
      snprintf(outcome, sizeof outcome, "fewer than %d %s", y, many);
      break;
    case Kind::Exactly:
      if (y == 1)
        snprintf(outcome, sizeof outcome, x == 2 ? "exactly one heads" : "exactly one %s", one);
      else
        snprintf(outcome, sizeof outcome, "exactly %d %s", y, many);
      break;
  }
  if (x > 20 || (x != 2 && x != 6 && x != 20))
    snprintf(buf, n, "You %s with %d slices %d times. Chance of %s?", act, x, z, outcome);
  else
    snprintf(buf, n, "You %s %d times. Chance of %s?", act, z, outcome);
}

void OddsActivity::drawThing(const int cx, const int cy, const int r) {
  if (x == 2) {
    renderer.fillRoundedRect(cx - r, cy - r, 2 * r, 2 * r, r, Color::LightGray);
    renderer.drawRoundedRect(cx - r, cy - r, 2 * r, 2 * r, 2, r, true);
    textCentered(NOTOSANS_18_FONT_ID, Rect{cx - r, cy - r, 2 * r, 2 * r}, "H", true, true);
  } else if (x == 6) {
    const int s = r * 2 - 8;
    renderer.drawRoundedRect(cx - s / 2, cy - s / 2, s, s, 2, 8, true);
    const int o = s / 4;
    const int dx[6] = {-1, -1, -1, 1, 1, 1}, dy[6] = {-1, 0, 1, -1, 0, 1};
    for (int i = 0; i < 6; ++i)
      renderer.fillRoundedRect(cx + dx[i] * o - 5, cy + dy[i] * o - 5, 10, 10, 5, Color::Black);
  } else {
    // Spinner: x slices, one filled.
    renderer.drawRoundedRect(cx - r, cy - r, 2 * r, 2 * r, 2, r, true);
    for (int i = 0; i < x; ++i) {
      const float a = -1.5707963f + i * 6.2831853f / x;
      renderer.drawLine(cx, cy, cx + static_cast<int>(r * std::cos(a)), cy + static_cast<int>(r * std::sin(a)), 1,
                        true);
    }
    const float a0 = -1.5707963f, a1 = -1.5707963f + 6.2831853f / x;
    const int xs[3] = {cx, cx + static_cast<int>(r * std::cos(a0)), cx + static_cast<int>(r * std::cos(a1))};
    const int ys[3] = {cy, cy + static_cast<int>(r * std::sin(a0)), cy + static_cast<int>(r * std::sin(a1))};
    renderer.fillPolygon(xs, ys, 3, true);
    renderer.fillRoundedRect(cx - 4, cy - 4, 8, 8, 4, Color::Black);
    if (x == 20) textCentered(UI_10_FONT_ID, Rect{cx - 20, cy + r / 3, 40, 20}, "20", true, true);
  }
}

void OddsActivity::draw() {
  const Rect c = content();
  char buf[96];
  if (phase == Phase::Setup) {
    int y = c.y + 20;
    textCentered(NOTOSANS_18_FONT_ID, Rect{c.x, y, c.width, 40}, "What Are the Odds?", true, true);
    y += 50;
    textCentered(UI_10_FONT_ID, Rect{c.x, y, c.width, 24}, "Estimate the chance, then watch it play out 200 times.");
    y += 36;
    const char* rowLabels[6] = {"Mode",      mode == 1 ? "Difficulty" : "Players", "Question", "Odds", "Rounds",
                                "Start game"};
    snprintf(buf, sizeof buf, "%d", rounds);
    const char* rowValues[6] = {MODES[mode],
                                mode == 1 ? LEVELS[difficulty] : mode == 2 ? "2" : "-",
                                QUESTIONS[question],
                                RANGES[oddsRange],
                                buf,
                                nullptr};
    for (int i = 0; i < 6; ++i) {
      drawMenuRow(Rect{c.x + 40, y, c.width - 80, 46}, rowLabels[i], rowValues[i], setupRow == i);
      y += 54;
    }
    return;
  }
  questionText(buf, sizeof buf);
  // Question, wrapped over two lines by splitting at the last space that fits.
  const int maxW = c.width - 24;
  if (textWidth(UI_12_FONT_ID, buf, true) > maxW) {
    int cut = static_cast<int>(strlen(buf));
    while (cut > 0) {
      while (cut > 0 && buf[cut] != ' ') --cut;
      buf[cut] = 0;
      if (textWidth(UI_12_FONT_ID, buf, true) <= maxW) {
        text(UI_12_FONT_ID, c.x + 12, c.y + 4, buf, true, true);
        text(UI_12_FONT_ID, c.x + 12, c.y + 30, buf + cut + 1, true, true);
        break;
      }
      buf[cut] = ' ';
      --cut;
    }
  } else {
    textCentered(UI_12_FONT_ID, Rect{c.x, c.y + 4, c.width, 28}, buf, true, true);
  }
  const bool done = phase == Phase::Reveal || phase == Phase::Over || (phase == Phase::Menu && simulated);
  // Thing on the left, chart on the right.
  const int top = c.y + 66;
  drawThing(c.x + 70, top + 60, 50);
  thingLabel(buf, sizeof buf);
  textCentered(UI_10_FONT_ID, Rect{c.x + 10, top + 120, 120, 22}, buf, true, true);
  snprintf(buf, sizeof buf, "%d tries", z);
  textCentered(UI_10_FONT_ID, Rect{c.x + 10, top + 142, 120, 22}, buf);
  const int cx0 = c.x + 150, cw = c.width - 162, ch = 190;
  if (!done) {
    // One run of the tries as empty circles.
    int cols = static_cast<int>(std::ceil(std::sqrt(z * static_cast<float>(cw) / (ch - 24))));
    if (cols < 8) cols = 8;
    if (cols > z) cols = z;
    const int rws = (z + cols - 1) / cols;
    int cell = cw / cols;
    if (cell > (ch - 24) / rws) cell = (ch - 24) / rws;
    if (cell > 30) cell = 30;
    snprintf(buf, sizeof buf, "Each circle is one try: %d in all", z);
    textCentered(UI_10_FONT_ID, Rect{cx0, top, cw, 20}, buf);
    const int gx = cx0 + (cw - cols * cell) / 2, gy = top + 24;
    for (int i = 0; i < z; ++i) {
      const int rr = cell * 3 / 10;
      const int px = gx + (i % cols) * cell + cell / 2, py = gy + (i / cols) * cell + cell / 2;
      renderer.drawRoundedRect(px - rr, py - rr, 2 * rr, 2 * rr, 1, rr, true);
    }
  } else {
    int kMax = 0;
    float cum = 0;
    while (kMax < z && cum + dist[kMax] < 0.998f) cum += dist[kMax++];
    if (kMax < y + 1) kMax = y + 1;
    if (kMax < 3) kMax = 3;
    if (kMax > z) kMax = z;
    const int cols = kMax + 1;
    float peak = 1;
    for (int k = 0; k < cols; ++k) {
      if (dist[k] * RUNS > peak) peak = dist[k] * RUNS;
      if (tally[k] > peak) peak = tally[k];
    }
    textCentered(UI_10_FONT_ID, Rect{cx0, top, cw, 20}, "Hits: exact (outline) · 200 runs (filled)");
    const int base = top + ch - 22, chartTop = top + 24;
    const float unit = (base - chartTop) / peak;
    const float colW = static_cast<float>(cw) / cols;
    const int barW = colW * 0.7f > 36 ? 36 : static_cast<int>(colW * 0.7f);
    const int every = (cols + 11) / 12;
    for (int k = 0; k < cols; ++k) {
      const int bx = cx0 + static_cast<int>(colW * k + (colW - barW) / 2);
      const int simH = static_cast<int>(tally[k] * unit);
      if (counts(k))
        renderer.fillRect(bx, base - simH, barW, simH, true);
      else
        renderer.fillRectDither(bx, base - simH, barW, simH, Color::LightGray);
      const int exactH = static_cast<int>(dist[k] * RUNS * unit);
      renderer.drawRect(bx, base - exactH, barW, exactH, 1, true);
      if (k % every == 0 || k == y) {
        snprintf(buf, sizeof buf, "%d", k);
        textCentered(UI_10_FONT_ID, Rect{bx - 10, base + 2, barW + 20, 18}, buf, true, counts(k));
      }
    }
    renderer.fillRect(cx0, base, cw, 2, true);
  }
  int y0 = top + ch + 10;
  if (!done) {
    snprintf(buf, sizeof buf, "%d%%", value);
    textCentered(NOTOSANS_18_FONT_ID, Rect{c.x + 10, y0, 130, 50}, buf, true, true);
    renderer.drawRect(c.x + 150, y0 + 16, c.width - 170, 18, 2, true);
    renderer.fillRect(c.x + 150, y0 + 16, (c.width - 170) * value / 100, 18, true);
    textCentered(UI_10_FONT_ID, Rect{c.x + 150, y0 + 38, c.width - 170, 20},
                 "Side keys ±1 · Left/Right ±10 · Select locks in");
  } else {
    // 0-100% scale with the answer and everyone's guesses.
    const int sx0 = c.x + 40, sx1 = c.x + c.width - 40, sy = y0 + 40;
    renderer.fillRect(sx0, sy, sx1 - sx0, 2, true);
    for (int t = 0; t <= 100; t += 25) {
      const int xx = sx0 + (sx1 - sx0) * t / 100;
      renderer.fillRect(xx, sy, 2, 7, true);
      snprintf(buf, sizeof buf, "%d%%", t);
      textCentered(UI_10_FONT_ID, Rect{xx - 20, sy + 9, 40, 16}, buf);
    }
    const int ax = sx0 + static_cast<int>((sx1 - sx0) * answer / 100);
    renderer.fillRoundedRect(ax - 7, sy - 7, 14, 14, 7, Color::Black);
    for (int p = 0; p < playerCount(); ++p) {
      const int gx = sx0 + static_cast<int>((sx1 - sx0) * guess[p] / 100);
      renderer.fillRect(gx - 1, sy - 24 - p * 16, 3, 24 + p * 16, true);
      snprintf(buf, sizeof buf, "%s %.1f%%",
               playerCount() == 1 ? ""
               : p == 0           ? "You"
               : isComputer(1)    ? "CPU"
                                  : "P2",
               guess[p]);
      int lx = gx - 40;
      if (lx < c.x + 4) lx = c.x + 4;
      if (lx + 80 > c.x + c.width - 4) lx = c.x + c.width - 84;
      textCentered(UI_10_FONT_ID, Rect{lx, sy - 40 - p * 16, 80, 16}, buf, true, true);
    }
  }
  y0 += 64;
  // Players row
  const int pw = (c.width - 28 - (playerCount() - 1) * 8) / playerCount();
  for (int p = 0; p < playerCount(); ++p) {
    const Rect r{c.x + 14 + p * (pw + 8), y0, pw, 48};
    const bool active = phase == Phase::Guess && p == turn;
    if (active) renderer.fillRect(r.x, r.y, r.width, r.height, true);
    renderer.drawRect(r.x, r.y, r.width, r.height, 2, true);
    const char* name = playerCount() == 1 ? "You" : p == 0 ? "You" : isComputer(1) ? "Computer" : "Player 2";
    if (done)
      snprintf(buf, sizeof buf, "%s  %d pts  (+%d, said %.1f%%)", name, points[p], lastPoints[p], guess[p]);
    else
      snprintf(buf, sizeof buf, "%s  %d pts  %s", name, points[p],
               guess[p] >= 0 ? "locked in"
               : active      ? "choosing…"
                             : "waiting");
    textCentered(UI_10_FONT_ID, r, buf, !active, true);
  }
  y0 += 54;
  if (done) {
    snprintf(buf, sizeof buf, "Exact chance %.1f%%. Played out: %d of %d runs.", answer, simHits, RUNS);
    textCentered(UI_10_FONT_ID, Rect{c.x, y0, c.width, 22}, buf);
    if (phase == Phase::Over || (phase == Phase::Menu && roundNumber >= rounds)) {
      if (playerCount() == 1)
        snprintf(buf, sizeof buf, "Final score: %d of %d.", points[0], rounds * 100);
      else if (points[0] == points[1])
        snprintf(buf, sizeof buf, "It's a tie at %d points!", points[0]);
      else
        snprintf(buf, sizeof buf, "%s with %d points!",
                 points[0] > points[1] ? "You win" : (isComputer(1) ? "The computer wins" : "Player 2 wins"),
                 points[0] > points[1] ? points[0] : points[1]);
      textCentered(UI_12_FONT_ID, Rect{c.x, y0 + 24, c.width, 26}, buf, true, true);
    }
  } else {
    textCentered(
        UI_10_FONT_ID, Rect{c.x, y0, c.width, 22},
        turn == 0 ? "Your turn: set your estimate, then lock it in." : "Player 2's turn (the first answer is hidden).");
  }
  if (phase == Phase::Menu) {
    const char* items[MENU_COUNT] = {"Resume", "New game", "Exit to apps"};
    const Rect in = panel(320, 60 + MENU_COUNT * 56, "The Odds");
    for (int i = 0; i < MENU_COUNT; ++i)
      drawMenuRow(Rect{in.x, in.y + i * 56, in.width, 48}, items[i], nullptr, i == menuRow);
  }
}
