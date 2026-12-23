#include "OutbidActivity.h"

#include <Arduino.h>
#include <esp_random.h>

#include <cmath>

#include "AxiomCommon.h"
#include "fontIds.h"

namespace {
const char* LEVELS[3] = {"Easy", "Normal", "Hard"};
constexpr float PRIOR_RATIOS[10] = {0, 0.2f, 0.5f, 0.8f, 1, 1, 1.15f, 1.35f, 1.7f, 2.3f};
// temperature, learnWeight, randomChance, memory
constexpr float TEMPERATURE[3] = {0.06f, 0.025f, 0.008f};
constexpr float LEARN_WEIGHT[3] = {0, 1.5f, 3};
constexpr float RANDOM_CHANCE[3] = {0.25f, 0.05f, 0};
constexpr int MEMORY[3] = {0, 6, 10};
constexpr int UNIT_CHOICES[3] = {50, 100, 200};
constexpr int ROUND_CHOICES[4] = {3, 5, 7, 9};

float strengthShare(float x, float y) { return x + y == 0 ? 0 : (x * x) / (x * x + y * y); }
}  // namespace

X3AppActivity::SoftKeys OutbidActivity::softKeys() const {
  switch (phase) {
    case Phase::Setup:
      return {"< Change", "Change >", "Prev", "Next", "Start", "Exit"};
    case Phase::Bid:
      return {"-1", "+1", "-5", "+5", "Lock in", "Menu"};
    case Phase::Pass:
      return {"", "", "", "", "I'm Player 2", "Menu"};
    case Phase::Reveal:
      return {"", "", "", "", "Next round", "Menu"};
    case Phase::Over:
      return {"", "", "", "", "New game", "Menu"};
    case Phase::Menu:
      return {"", "", "Prev", "Next", "Choose", "Resume"};
  }
  return {"", "", "", "", "", ""};
}

const char* OutbidActivity::subtitle() const {
  if (phase == Phase::Setup) return "Same units, secret bids";
  snprintf(subtitleBuf, sizeof subtitleBuf, "Round %d of %d · first to %d", played + 1 > rounds ? rounds : played + 1,
           rounds, winsNeeded);
  return subtitleBuf;
}

int OutbidActivity::fairShare(const int p) const {
  const int need = winsToGo(p) > 0 ? winsToGo(p) : 1;
  const int f = static_cast<int>(std::lround(static_cast<float>(units[p]) / need));
  return f > units[p] ? units[p] : f;
}

void OutbidActivity::newGame() {
  units[0] = units[1] = unitsSetting;
  wins[0] = wins[1] = 0;
  played = 0;
  winsNeeded = rounds / 2 + 1;
  over = false;
  winner = -1;
  bidder = 0;
  bid = 0;
  phase = Phase::Bid;
  refreshWhole();
}

float OutbidActivity::positionValue(const int aUnits, const int bUnits, const int aNeed, const int bNeed,
                                    const int left) {
  if (aNeed <= 0) return 1;
  if (bNeed <= 0) return 0;
  if (left <= 0) return aNeed < bNeed ? 1 : aNeed > bNeed ? 0 : 0.5f;
  float pA = left >= aNeed
                 ? strengthShare(static_cast<float>(aUnits) / aNeed, static_cast<float>(bUnits) / (left - aNeed + 1))
                 : 0;
  float pB = left >= bNeed
                 ? strengthShare(static_cast<float>(bUnits) / bNeed, static_cast<float>(aUnits) / (left - bNeed + 1))
                 : 0;
  const float total = pA + pB;
  if (total > 1) {
    pA /= total;
    pB /= total;
  }
  const float undecided = 1 - pA - pB;
  const float leanA = aNeed < bNeed ? 0.75f : aNeed > bNeed ? 0.25f : 0.5f;
  return pA + undecided * leanA;
}

int OutbidActivity::computerBid() {
  axiom::Rng rng(esp_random());
  const int me = 1, human = 0;
  const int myNeed = winsToGo(me), theirNeed = winsToGo(human), left = rounds - played;
  if (rng.unit() < RANDOM_CHANCE[difficulty]) {
    const int cap = std::min(units[me], static_cast<int>(std::lround(fairShare(me) * 1.5f)));
    return rng.below(cap + 1);
  }
  // Predicted human bids with weights.
  int pbid[22];
  float pw[22];
  int pn = 0;
  const float fair = static_cast<float>(units[human]) / (theirNeed > 0 ? theirNeed : 1);
  for (int i = 0; i < 10; ++i) {
    pbid[pn] = std::max(0, std::min(units[human], static_cast<int>(std::lround(PRIOR_RATIOS[i] * fair))));
    pw[pn++] = 1;
  }
  if (LEARN_WEIGHT[difficulty] > 0) {
    const int from = observedCount > MEMORY[difficulty] ? observedCount - MEMORY[difficulty] : 0;
    for (int i = from; i < observedCount; ++i) {
      pbid[pn] = std::max(0, std::min(units[human], static_cast<int>(std::lround(observed[i] * fair))));
      pw[pn++] = LEARN_WEIGHT[difficulty];
    }
  }
  pbid[pn] = units[human];
  pw[pn++] = 0.5f;
  float totalWeight = 0;
  for (int i = 0; i < pn; ++i) totalWeight += pw[i];
  // Score every bid; keep scores on the heap (units can be 200).
  std::unique_ptr<float[]> scores(new (std::nothrow) float[units[me] + 1]);
  if (!scores) return fairShare(me);
  float best = -1;
  for (int b = 0; b <= units[me]; ++b) {
    float value = 0;
    for (int i = 0; i < pn; ++i) {
      const int myWin = b > pbid[i] ? 1 : 0, theirWin = pbid[i] > b ? 1 : 0;
      value +=
          pw[i] * positionValue(units[me] - b, units[human] - pbid[i], myNeed - myWin, theirNeed - theirWin, left - 1);
    }
    scores[b] = value / totalWeight;
    if (scores[b] > best) best = scores[b];
  }
  float sum = 0;
  for (int b = 0; b <= units[me]; ++b) {
    scores[b] = std::exp((scores[b] - best) / TEMPERATURE[difficulty]);
    sum += scores[b];
  }
  float pick = rng.unit() * sum;
  for (int b = 0; b <= units[me]; ++b) {
    pick -= scores[b];
    if (pick <= 0) return b;
  }
  return units[me];
}

void OutbidActivity::lockIn() {
  const int p = bidder;
  const int amount = std::max(0, std::min(units[p], bid));
  pending[p] = amount;
  if (vsComputer) {
    const int unitsBefore = units[0], needBefore = winsToGo(0);
    pending[1] = computerBid();
    const float fair = static_cast<float>(unitsBefore) / (needBefore > 0 ? needBefore : 1);
    if (fair > 0) {
      if (observedCount == 10) {
        for (int i = 1; i < 10; ++i) observed[i - 1] = observed[i];
        observedCount = 9;
      }
      observed[observedCount++] = std::min(4.0f, amount / fair);
    }
    resolve();
    return;
  }
  if (p == 0) {
    phase = Phase::Pass;
    refreshWhole();
  } else {
    resolve();
  }
}

void OutbidActivity::resolve() {
  const int a = pending[0], b = pending[1];
  const int w = a > b ? 0 : b > a ? 1 : -1;
  units[0] -= a;
  units[1] -= b;
  if (w >= 0) wins[w]++;
  bids[played][0] = a;
  bids[played][1] = b;
  roundWinner[played] = w;
  ++played;
  const int left = rounds - played;
  if (wins[0] >= winsNeeded || wins[0] > wins[1] + left) {
    over = true;
    winner = 0;
  } else if (wins[1] >= winsNeeded || wins[1] > wins[0] + left) {
    over = true;
    winner = 1;
  } else if (left == 0) {
    over = true;
    winner = -1;
  }
  phase = over ? Phase::Over : Phase::Reveal;
  refreshWhole();
}

void OutbidActivity::handleInput() {
  using K = AppInput;
  switch (phase) {
    case Phase::Setup:
      if (keys.pressed(K::B3)) {
        setupRow = (setupRow + 4) % 5;
        refreshWhole();
      }
      if (keys.pressed(K::B4)) {
        setupRow = (setupRow + 1) % 5;
        refreshWhole();
      }
      if (keys.pressed(K::B1) || keys.pressed(K::B2)) {
        const int d = keys.pressed(K::B2) ? 1 : -1;
        if (setupRow == 0)
          vsComputer = !vsComputer;
        else if (setupRow == 1 && vsComputer)
          difficulty = (difficulty + d + 3) % 3;
        else if (setupRow == 2) {
          int i = 1;
          for (int k = 0; k < 3; ++k)
            if (UNIT_CHOICES[k] == unitsSetting) i = k;
          unitsSetting = UNIT_CHOICES[(i + d + 3) % 3];
        } else if (setupRow == 3) {
          int i = 1;
          for (int k = 0; k < 4; ++k)
            if (ROUND_CHOICES[k] == rounds) i = k;
          rounds = ROUND_CHOICES[(i + d + 4) % 4];
        } else {
          newGame();
          return;
        }
        refreshWhole();
      }
      if (keys.released(K::S1)) newGame();
      if (keys.released(K::S2)) finish();
      break;
    case Phase::Bid: {
      const int cap = units[bidder];
      bool changed = false;
      if (keys.repeat(K::B1)) {
        bid = std::max(0, bid - 1);
        changed = true;
      }
      if (keys.repeat(K::B2)) {
        bid = std::min(cap, bid + 1);
        changed = true;
      }
      if (keys.repeat(K::B3)) {
        bid = std::max(0, bid - 5);
        changed = true;
      }
      if (keys.repeat(K::B4)) {
        bid = std::min(cap, bid + 5);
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
    case Phase::Pass:
      if (keys.released(K::S1)) {
        bidder = 1;
        bid = 0;
        phase = Phase::Bid;
        refreshWhole();
      }
      if (keys.released(K::S2)) {
        menuRow = 0;
        phase = Phase::Menu;
        refreshWhole();
      }
      break;
    case Phase::Reveal:
      if (keys.released(K::S1)) {
        bidder = 0;
        bid = 0;
        phase = Phase::Bid;
        refreshWhole();
      }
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
        phase = over ? Phase::Over : (played == 0 && bidder == 0 ? Phase::Bid : (vsComputer ? Phase::Bid : Phase::Bid));
        refreshWhole();
      }
      if (keys.released(K::S1)) {
        if (menuRow == 0) {
          phase = over ? Phase::Over : Phase::Bid;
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

void OutbidActivity::draw() {
  const Rect c = content();
  const char* names[2] = {vsComputer ? "You" : "Player 1", vsComputer ? "Computer" : "Player 2"};
  char buf[64];
  if (phase == Phase::Setup) {
    int y = c.y + 36;
    textCentered(NOTOSANS_18_FONT_ID, Rect{c.x, y, c.width, 40}, "Outbid", true, true);
    y += 54;
    textCentered(UI_10_FONT_ID, Rect{c.x, y, c.width, 26},
                 "Win a round by outbidding, or bid nothing and let them waste units.");
    y += 46;
    drawMenuRow(Rect{c.x + 40, y, c.width - 80, 48}, "Mode", vsComputer ? "Vs computer" : "2 players", setupRow == 0);
    y += 56;
    drawMenuRow(Rect{c.x + 40, y, c.width - 80, 48}, "Difficulty", vsComputer ? LEVELS[difficulty] : "-",
                setupRow == 1);
    y += 56;
    snprintf(buf, sizeof buf, "%d", unitsSetting);
    drawMenuRow(Rect{c.x + 40, y, c.width - 80, 48}, "Units each", buf, setupRow == 2);
    y += 56;
    snprintf(buf, sizeof buf, "%d", rounds);
    drawMenuRow(Rect{c.x + 40, y, c.width - 80, 48}, "Rounds", buf, setupRow == 3);
    y += 56;
    drawMenuRow(Rect{c.x + 40, y, c.width - 80, 48}, "Start game", nullptr, setupRow == 4);
    return;
  }
  // Round track
  const int tw = (c.width - 28) / rounds;
  for (int i = 0; i < rounds; ++i) {
    const Rect r{c.x + 14 + i * tw, c.y + 6, tw - 4, 58};
    const bool now = i == played && !over;
    if (now)
      renderer.fillRect(r.x, r.y, r.width, r.height, true);
    else
      renderer.drawRect(r.x, r.y, r.width, r.height, 2, true);
    snprintf(buf, sizeof buf, "R%d", i + 1);
    textCentered(UI_10_FONT_ID, Rect{r.x, r.y + 2, r.width, 18}, buf, !now, true);
    if (i < played) {
      snprintf(buf, sizeof buf, "%d-%d", bids[i][0], bids[i][1]);
      textCentered(UI_10_FONT_ID, Rect{r.x, r.y + 20, r.width, 18}, buf, true, true);
      textCentered(UI_10_FONT_ID, Rect{r.x, r.y + 38, r.width, 18},
                   roundWinner[i] < 0    ? "Tie"
                   : roundWinner[i] == 0 ? (vsComputer ? "You" : "P1")
                                         : (vsComputer ? "CPU" : "P2"));
    } else {
      textCentered(UI_10_FONT_ID, Rect{r.x, r.y + 26, r.width, 18}, now ? "Now" : "?", !now);
    }
  }
  // Player cards
  const int cw = (c.width - 36) / 2;
  for (int p = 0; p < 2; ++p) {
    const Rect r{c.x + 14 + p * (cw + 8), c.y + 74, cw, 100};
    const bool active = phase == Phase::Bid && bidder == p;
    renderer.drawRect(r.x, r.y, r.width, r.height, active ? 4 : 2, true);
    text(UI_12_FONT_ID, r.x + 10, r.y + 8, names[p], true, true);
    snprintf(buf, sizeof buf, "Units left %d", units[p]);
    text(UI_10_FONT_ID, r.x + 10, r.y + 36, buf);
    renderer.drawRect(r.x + 10, r.y + 58, r.width - 20, 10, 1, true);
    renderer.fillRect(r.x + 10, r.y + 58, (r.width - 20) * units[p] / (unitsSetting > 0 ? unitsSetting : 1), 10, true);
    snprintf(buf, sizeof buf, "Rounds won %d of %d", wins[p], winsNeeded);
    text(UI_10_FONT_ID, r.x + 10, r.y + 74, buf);
  }
  const Rect panelRect{c.x + 14, c.y + 186, c.width - 28, c.height - 196};
  renderer.drawRect(panelRect.x, panelRect.y, panelRect.width, panelRect.height, 2, true);
  const Phase shown = phase == Phase::Menu ? (over ? Phase::Over : Phase::Bid) : phase;
  if (shown == Phase::Bid) {
    const int p = bidder;
    snprintf(buf, sizeof buf, vsComputer ? "Your bid" : "%s, choose your bid", names[p]);
    textCentered(UI_12_FONT_ID, Rect{panelRect.x, panelRect.y + 8, panelRect.width, 30}, buf, true, true);
    snprintf(buf, sizeof buf, "You have %d units. Hidden until both lock in.", units[p]);
    textCentered(UI_10_FONT_ID, Rect{panelRect.x, panelRect.y + 40, panelRect.width, 24}, buf);
    snprintf(buf, sizeof buf, "%d", bid);
    // Big number as scaled glyphs
    const int n = static_cast<int>(strlen(buf));
    int widths[4] = {}, total = 0;
    for (int k = 0; k < n; ++k) {
      int32_t adv = 0;
      int top = 0;
      renderer.getCodepointMetrics(NOTOSANS_18_FONT_ID, buf[k], EpdFontFamily::BOLD, adv, top);
      widths[k] = ((adv >> 4) * 640) >> 8;
      total += widths[k];
    }
    int x = panelRect.x + (panelRect.width - total) / 2;
    const int baseline = panelRect.y + 140;
    for (int k = 0; k < n; ++k) {
      renderer.drawScaledCodepoint(NOTOSANS_18_FONT_ID, buf[k], EpdFontFamily::BOLD, x, baseline, 640);
      x += widths[k];
    }
    const int bx = panelRect.x + 40, bw = panelRect.width - 80;
    renderer.drawRect(bx, panelRect.y + 160, bw, 16, 2, true);
    if (units[p] > 0) renderer.fillRect(bx, panelRect.y + 160, bw * bid / units[p], 16, true);
    const char* labels[5] = {"Nothing", "Quarter", "Fair", "Half", "All in"};
    const int vals[5] = {0, (units[p] + 2) / 4, fairShare(p), (units[p] + 1) / 2, units[p]};
    for (int k = 0; k < 5; ++k) {
      const Rect r{panelRect.x + 24 + k * ((panelRect.width - 48) / 5), panelRect.y + 190,
                   (panelRect.width - 48) / 5 - 6, 46};
      renderer.drawRect(r.x, r.y, r.width, r.height, bid == vals[k] ? 3 : 1, true);
      textCentered(UI_10_FONT_ID, Rect{r.x, r.y + 2, r.width, 20}, labels[k]);
      snprintf(buf, sizeof buf, "%d", vals[k]);
      textCentered(UI_10_FONT_ID, Rect{r.x, r.y + 22, r.width, 20}, buf, true, true);
    }
    textCentered(UI_10_FONT_ID, Rect{panelRect.x, panelRect.y + 244, panelRect.width, 24},
                 "Side keys ±1 · Left/Right ±5 (hold to run) · Select locks in");
  } else if (shown == Phase::Pass) {
    textCentered(UI_12_FONT_ID, Rect{panelRect.x, panelRect.y + 40, panelRect.width, 30}, "Player 1 is locked in.",
                 true, true);
    textCentered(UI_10_FONT_ID, Rect{panelRect.x, panelRect.y + 80, panelRect.width, 26},
                 "Their bid is hidden. Pass the device to Player 2.");
    textCentered(UI_10_FONT_ID, Rect{panelRect.x, panelRect.y + 110, panelRect.width, 26}, "Select when Player 2 has it.");
  } else {
    snprintf(buf, sizeof buf, "Round %d reveal", played);
    textCentered(UI_12_FONT_ID, Rect{panelRect.x, panelRect.y + 8, panelRect.width, 30}, buf, true, true);
    const int rw = roundWinner[played - 1];
    for (int p = 0; p < 2; ++p) {
      const Rect r{panelRect.x + 30 + p * (panelRect.width / 2 - 20), panelRect.y + 46, panelRect.width / 2 - 50, 90};
      const bool lost = rw >= 0 && rw != p;
      if (!lost) renderer.fillRect(r.x, r.y, r.width, r.height, true);
      renderer.drawRect(r.x, r.y, r.width, r.height, 3, true);
      textCentered(UI_10_FONT_ID, Rect{r.x, r.y + 4, r.width, 20}, names[p], lost);
      snprintf(buf, sizeof buf, "%d", bids[played - 1][p]);
      textCentered(NOTOSANS_18_FONT_ID, Rect{r.x, r.y + 26, r.width, 50}, buf, lost, true);
    }
    const char* outcome = rw < 0    ? "Tie! Nobody wins this round."
                          : rw == 0 ? (vsComputer ? "You win the round!" : "Player 1 wins the round.")
                                    : (vsComputer ? "The computer wins the round." : "Player 2 wins the round.");
    textCentered(UI_12_FONT_ID, Rect{panelRect.x, panelRect.y + 146, panelRect.width, 28}, outcome, true, true);
    if (over) {
      const char* final = winner < 0    ? "It's a draw!"
                          : winner == 0 ? (vsComputer ? "You win the game!" : "Player 1 wins the game!")
                                        : (vsComputer ? "The computer wins the game." : "Player 2 wins the game!");
      textCentered(NOTOSANS_18_FONT_ID, Rect{panelRect.x, panelRect.y + 184, panelRect.width, 36}, final, true, true);
      snprintf(buf, sizeof buf, "%s %d won, %d unspent · %s %d won, %d unspent", names[0], wins[0], units[0], names[1],
               wins[1], units[1]);
      textCentered(UI_10_FONT_ID, Rect{panelRect.x, panelRect.y + 226, panelRect.width, 24}, buf);
    }
  }
  if (phase == Phase::Menu) {
    const char* items[MENU_COUNT] = {"Resume", "New game", "Exit to apps"};
    const Rect in = panel(320, 60 + MENU_COUNT * 56, "Outbid");
    for (int i = 0; i < MENU_COUNT; ++i)
      drawMenuRow(Rect{in.x, in.y + i * 56, in.width, 48}, items[i], nullptr, i == menuRow);
  }
}
