#include "HeartsActivity.h"

#include <Arduino.h>
#include <esp_random.h>

#include <cstdio>
#include <cstring>

#include "fontIds.h"

using cards::Card;
using cards::Set;
using K = AppInput;

namespace {
const char* const MENU_ITEMS[] = {"Resume", "Scores", "New game", "Exit to home"};
constexpr int MENU_COUNT = 4;
constexpr unsigned long HOLD_MS = 1100, BOT_MS = 420;
}  // namespace

void HeartsActivity::onEnter() {
  X3AppActivity::onEnter();
  phase = Phase::Title;
  titleRow = 0;
}

const char* HeartsActivity::subtitle() const {
  if (phase == Phase::Title) return "You vs three bots";
  snprintf(subtitleBuf, sizeof subtitleBuf, "Hand %d  |  pass %s  |  hearts %s  |  to %d", match.handNumber + 1,
           hearts::passLabel(hand.pass), hand.heartsBroken ? "broken" : "closed", match.target);
  return subtitleBuf;
}

X3AppActivity::SoftKeys HeartsActivity::softKeys() const {
  if (overlay == Overlay::Menu) return {"", "", "Up", "Down", "Choose", "Resume"};
  if (overlay == Overlay::Scores) return {"", "", "", "", "Close", "Menu"};
  switch (phase) {
    case Phase::Title:
      return {titleRow == 1 ? "< Change" : "", titleRow == 1 ? "Change >" : "", "Up", "Down", "Choose", "Exit"};
    case Phase::Passing: {
      static char pick[8];
      snprintf(pick, sizeof pick, "%d/3", picks.count());
      return {"< Card",
              "Card >",
              "Scores",
              picks.count() == 3 ? "Pass" : pick,
              picks.contains(cursorCard()) ? "Unpick" : "Pick",
              "Menu"};
    }
    case Phase::Playing:
      return {
          "< Card", "Card >", "Scores", byRank ? "By suit" : "By rank", myTurn() ? "Play" : (trickHeld ? "Next" : ""),
          "Menu"};
    case Phase::HandOver:
      return {"", "", "Scores", "", match.isOver() ? "Results" : "Next hand", "Menu"};
    default:
      return {"", "", "Scores", "", "New game", "Menu"};
  }
}

// ---- Input ----

void HeartsActivity::handleInput() {
  if (overlay != Overlay::None) {
    pressOverlay();
    return;
  }
  switch (phase) {
    case Phase::Title:
      pressTitle();
      break;
    case Phase::Passing:
    case Phase::Playing:
      pressTable();
      tick();
      break;
    case Phase::HandOver:
      if (keys.pressed(K::S1)) {
        nextHand();
      } else {
        pressCommon();
      }
      break;
    case Phase::GameOver:
      if (keys.pressed(K::S1)) {
        startGame();
      } else {
        pressCommon();
      }
      break;
  }
}

void HeartsActivity::pressCommon() {
  if (keys.pressed(K::B3)) {
    overlay = Overlay::Scores;
    refreshWhole();
  }
  if (keys.released(K::S2) && !keys.suppressedRelease(K::S2)) {
    menuRow = 0;
    overlay = Overlay::Menu;
    refreshWhole();
  }
}

void HeartsActivity::pressOverlay() {
  if (overlay == Overlay::Scores) {
    if (keys.pressed(K::S1) || keys.pressed(K::B3)) {
      overlay = Overlay::None;
      refreshWhole();
    } else if (keys.released(K::S2) && !keys.suppressedRelease(K::S2)) {
      menuRow = 0;
      overlay = Overlay::Menu;
      refreshWhole();
    }
    return;
  }
  if (keys.repeat(K::B3)) {
    menuRow = (menuRow + MENU_COUNT - 1) % MENU_COUNT;
    refreshWhole();
  } else if (keys.repeat(K::B4)) {
    menuRow = (menuRow + 1) % MENU_COUNT;
    refreshWhole();
  } else if (keys.released(K::S2) && !keys.suppressedRelease(K::S2)) {
    overlay = Overlay::None;
    refreshWhole();
  } else if (keys.pressed(K::S1)) {
    switch (menuRow) {
      case 0:
        overlay = Overlay::None;
        break;
      case 1:
        overlay = Overlay::Scores;
        break;
      case 2:
        overlay = Overlay::None;
        phase = Phase::Title;
        titleRow = 0;
        break;
      default:
        finish();
        return;
    }
    refreshWhole();
  }
}

void HeartsActivity::pressTitle() {
  if (keys.repeat(K::B3)) {
    titleRow = (titleRow + 2) % 3;
  } else if (keys.repeat(K::B4)) {
    titleRow = (titleRow + 1) % 3;
  } else if (keys.pressed(K::B1) || keys.pressed(K::B2)) {
    if (titleRow == 1) targetIndex = (targetIndex + (keys.pressed(K::B2) ? 1 : 2)) % 3;
  } else if (keys.pressed(K::S1)) {
    if (titleRow == 0) {
      startGame();
      return;
    }
    if (titleRow == 2) {
      finish();
      return;
    }
    targetIndex = (targetIndex + 1) % 3;
  } else if (keys.released(K::S2) && !keys.suppressedRelease(K::S2)) {
    finish();
    return;
  } else {
    return;
  }
  refreshWhole();
}

void HeartsActivity::pressTable() {
  if (keys.repeat(K::B1) || keys.repeat(K::B2)) {
    moveCursor(keys.repeat(K::B2) ? 1 : -1);
    const Rect r = handRect();
    refreshRect(r.x, r.y, r.width, r.height);
    return;
  }
  if (keys.pressed(K::S1)) {
    if (phase == Phase::Passing) {
      togglePick();
    } else if (trickHeld) {
      skipHold = true;
    } else {
      playSelected();
    }
    return;
  }
  if (keys.pressed(K::B4)) {
    if (phase == Phase::Passing) {
      if (picks.count() == 3) {
        confirmPass();
      } else {
        snprintf(message, sizeof message, "Pick 3 cards to pass (%d/3)", picks.count());
        const Rect r = tableRect();
        refreshRect(r.x, r.y, r.width, r.height);
      }
    } else {
      byRank = !byRank;
      setHand(hand.hands[0]);
      const Rect r = handRect();
      refreshRect(r.x, r.y, r.width, r.height);
    }
    return;
  }
  pressCommon();
}

// ---- Flow ----

void HeartsActivity::startGame() {
  match = hearts::Match{};
  match.target = target();
  overlay = Overlay::None;
  dealHand();
}

void HeartsActivity::nextHand() {
  if (match.isOver()) {
    phase = Phase::GameOver;
    refreshWhole();
    return;
  }
  dealHand();
}

void HeartsActivity::dealHand() {
  hand.deal(match.handNumber, esp_random());
  picks = Set{};
  received = Set{};
  trickHeld = false;
  skipHold = false;
  cursor = 0;
  setHand(hand.hands[0]);
  if (hand.isPassing()) {
    phase = Phase::Passing;
    snprintf(message, sizeof message, "Pick 3 cards to pass %s to %s", hearts::passLabel(hand.pass),
             cards::SEAT_NAMES[hearts::passTarget(hand.pass, 0)]);
  } else {
    phase = Phase::Playing;
    snprintf(message, sizeof message, "No passing this hand");
    schedule();
  }
  refreshWhole();
}

void HeartsActivity::togglePick() {
  const Card c = cursorCard();
  if (!c.valid()) return;
  if (picks.contains(c)) {
    picks.remove(c);
  } else if (picks.count() < 3) {
    picks.insert(c);
  } else {
    snprintf(message, sizeof message, "Already 3 picked: unpick one first");
  }
  if (picks.count() == 3) {
    snprintf(message, sizeof message, "Right passes these 3 to %s", cards::SEAT_NAMES[hearts::passTarget(hand.pass, 0)]);
  }
  refreshWhole();
}

void HeartsActivity::confirmPass() {
  Set all[4];
  all[0] = picks;
  for (int s = 1; s < 4; ++s) {
    Card out[3];
    hearts::ai::choosePass(hand.hands[s], out);
    for (int k = 0; k < 3; ++k) all[s].insert(out[k]);
  }
  int from = 0;
  for (int s = 0; s < 4; ++s) {
    if (hearts::passTarget(hand.pass, s) == 0) from = s;
  }
  hand.applyPasses(all);
  received = hand.passed[from];
  picks = Set{};
  phase = Phase::Playing;
  setHand(hand.hands[0]);
  char names[16] = "";
  Card got[3];
  const int n = received.list(got, 3);
  for (int i = 0; i < n; ++i) {
    char nm[4];
    cards::shortName(got[i], nm);
    strlcat(names, nm, sizeof names);
    if (i + 1 < n) strlcat(names, " ", sizeof names);
  }
  snprintf(message, sizeof message, "Got %s from %s", names, cards::SEAT_NAMES[from]);
  refreshWhole();
  schedule();
}

void HeartsActivity::playSelected() {
  if (!myTurn()) return;
  const Card c = cursorCard();
  if (!c.valid()) return;
  if (!hand.legal(0).contains(c)) {
    if (hand.tricksPlayed == 0 && hand.trick.count == 0) {
      snprintf(message, sizeof message, "Lead the 2 of clubs to start");
    } else if (hand.trick.ledSuit() >= 0) {
      if (hand.hands[0].has(hand.trick.ledSuit())) {
        snprintf(message, sizeof message, "You must follow %s", cards::suitName(hand.trick.ledSuit()));
      } else {
        snprintf(message, sizeof message, "No points on the first trick");
      }
    } else {
      snprintf(message, sizeof message, "Hearts aren't broken yet");
    }
    const Rect r = tableRect();
    refreshRect(r.x, r.y, r.width, r.height);
    return;
  }
  commit(c);
}

void HeartsActivity::yourTurnText(char* out, const int cap) const {
  if (hand.trick.count == 0) {
    snprintf(out, cap, "%s", hand.tricksPlayed == 0 ? "Lead the 2 of clubs" : "Your lead");
  } else {
    snprintf(out, cap, "Your turn (%s led)", cards::suitName(hand.trick.ledSuit()));
  }
}

void HeartsActivity::commit(const Card c) {
  const int seat = hand.turn;
  const int w = hand.play(c);
  if (seat == 0) {
    received = Set{};
    setHand(hand.hands[0]);
  }
  if (w >= 0) {
    shownTrick = hand.lastTrick;
    shownWinner = w;
    trickHeld = true;
    skipHold = false;
    holdUntil = millis() + HOLD_MS;
    int pts = 0;
    for (int i = 0; i < 4; ++i) pts += hearts::points(shownTrick.played[i]);
    if (pts > 0) {
      snprintf(message, sizeof message, "%s take%s it (+%d)", w == 0 ? "You" : cards::SEAT_NAMES[w], w == 0 ? "" : "s",
               pts);
    } else {
      snprintf(message, sizeof message, "%s take%s it", w == 0 ? "You" : cards::SEAT_NAMES[w], w == 0 ? "" : "s");
    }
  } else {
    if (hand.turn == 0) {
      yourTurnText(message, sizeof message);
    } else {
      snprintf(message, sizeof message, "%s...", cards::SEAT_NAMES[hand.turn]);
    }
    schedule();
  }
  refreshWhole();
}

void HeartsActivity::collect() {
  trickHeld = false;
  if (hand.isOver()) {
    endHand();
    return;
  }
  if (hand.turn == 0) {
    yourTurnText(message, sizeof message);
  } else {
    snprintf(message, sizeof message, "%s leads", cards::SEAT_NAMES[hand.turn]);
  }
  schedule();
  refreshWhole();
}

void HeartsActivity::endHand() {
  hand.handScores(lastScores);
  match.record(lastScores);
  const int m = hand.moonShooter();
  if (m >= 0) {
    snprintf(message, sizeof message, "%s shot the moon!", m == 0 ? "You" : cards::SEAT_NAMES[m]);
  } else {
    snprintf(message, sizeof message, "Hand over: you took %d", lastScores[0]);
  }
  phase = Phase::HandOver;
  refreshWhole();
}

void HeartsActivity::schedule() {
  if (phase != Phase::Playing || hand.isOver() || trickHeld) return;
  if (hand.turn == 0) {
    focusLegal();
    return;
  }
  botAt = millis() + BOT_MS;
}

void HeartsActivity::focusLegal() {
  const Set legal = hand.legal(0);
  if (shownCount == 0) return;
  clampCursor();
  if (!legal.contains(shown[cursor])) {
    for (int i = 0; i < shownCount; ++i) {
      if (legal.contains(shown[i])) {
        cursor = i;
        break;
      }
    }
  }
  yourTurnText(message, sizeof message);
}

// Timed events: bots play after a pause, a finished trick is collected after a hold.
void HeartsActivity::tick() {
  if (phase != Phase::Playing || overlay != Overlay::None) return;
  const unsigned long now = millis();
  if (trickHeld) {
    if (skipHold || static_cast<long>(now - holdUntil) >= 0) collect();
    return;
  }
  if (hand.turn != 0 && !hand.isOver() && static_cast<long>(now - botAt) >= 0) {
    commit(hearts::ai::choosePlay(hand, hand.turn));
  }
}

// ---- Drawing ----

void HeartsActivity::draw() {
  if (phase == Phase::Title) {
    drawTitle();
    return;
  }
  drawTable();
  switch (overlay) {
    case Overlay::Menu:
      drawMenuPanel("Paused", MENU_ITEMS, MENU_COUNT, menuRow);
      break;
    case Overlay::Scores:
      drawScores();
      break;
    default:
      if (phase == Phase::HandOver) drawHandOver();
      if (phase == Phase::GameOver) drawGameOver();
      break;
  }
}

void HeartsActivity::drawTitle() {
  const Rect c = content();
  const int y0 = c.y + 20;
  cards::drawCard(renderer, Card{12, cards::Spades}, 126, y0, 84, 118);
  cards::drawCard(renderer, Card{14, cards::Hearts}, 198, y0 - 8, 84, 118);
  cards::drawCard(renderer, Card{2, cards::Clubs}, 270, y0, 84, 118);
  int y = y0 + 130;
  textCentered(NOTOSANS_18_FONT_ID, Rect{0, y, W, 40}, "Hearts", true, true);
  y += 48;
  textCentered(UI_12_FONT_ID, Rect{0, y, W, fontH()}, "Avoid hearts and the queen of spades.");
  y += fontH() + 2;
  textCentered(UI_12_FONT_ID, Rect{0, y, W, fontH()}, "Lowest score wins.");
  y += fontH() + 20;
  char v[8];
  snprintf(v, sizeof v, "%d", target());
  drawMenuRow(Rect{36, y, W - 72, 44}, "Start game", nullptr, titleRow == 0);
  drawMenuRow(Rect{36, y + 56, W - 72, 44}, "Game to", v, titleRow == 1);
  drawMenuRow(Rect{36, y + 112, W - 72, 44}, "Exit to home", nullptr, titleRow == 2);
  y += 180;
  textCentered(UI_10_FONT_ID, Rect{0, y, W, 20}, "Each heart is 1 point, the queen of spades 13.");
  textCentered(UI_10_FONT_ID, Rect{0, y + 22, W, 20}, "Take all 26 to shoot the moon: everyone else gets 26.");
  textCentered(UI_10_FONT_ID, Rect{0, y + 54, W, 20},
               "Pass 3 cards left, right, across, then none. Lead the 2 of clubs.");
}

void HeartsActivity::drawTable() {
  char lines[4][28];
  const char* linePtrs[4];
  for (int s = 0; s < 4; ++s) {
    snprintf(lines[s], sizeof lines[s], "%d pts  |  %d", hand.pts[s], match.totals[s]);
    linePtrs[s] = lines[s];
  }
  const int turn = phase == Phase::Playing && !trickHeld && !hand.isOver() ? hand.turn : -1;
  drawPlates(cards::SEAT_NAMES, linePtrs, turn == 0 ? -1 : turn);
  if (phase == Phase::Passing) {
    drawPassPanel();
  } else if (trickHeld) {
    drawTrick(shownTrick, shownWinner);
  } else {
    drawTrick(hand.trick, -1);
  }
  drawMessage();
  drawYourPlate(lines[0], turn == 0, "your turn");
  const bool showCursor = phase == Phase::Passing || phase == Phase::Playing;
  drawHand(showCursor, picks, myTurn(), myTurn() ? hand.legal(0) : Set{}, received, false);
}

void HeartsActivity::drawPassPanel() {
  char heading[32];
  snprintf(heading, sizeof heading, "Pass to %s", cards::SEAT_NAMES[hearts::passTarget(hand.pass, 0)]);
  const Rect in = centrePanel(290, 170, heading);
  Card list[3];
  int n = 0;
  for (int i = 0; i < shownCount && n < 3; ++i) {
    if (picks.contains(shown[i])) list[n++] = shown[i];
  }
  const int cw = 62, ch = 88, gap = 10;
  const int x0 = in.x + (in.width - 3 * cw - 2 * gap) / 2;
  for (int i = 0; i < 3; ++i) {
    const int x = x0 + i * (cw + gap);
    if (i < n) {
      cards::drawCard(renderer, list[i], x, in.y, cw, ch);
    } else {
      cards::drawEmptySlot(renderer, x, in.y, cw, ch);
    }
  }
  textCentered(UI_10_FONT_ID, Rect{in.x, in.y + ch + 6, in.width, 20}, "Select picks  |  Right passes");
}

void HeartsActivity::drawScores() {
  const int rowH = fontH() + 2;
  const int shownHands = match.handNumber < 8 ? match.handNumber : 8;
  const Rect in = panel(440, 120 + rowH * (shownHands + 4), "Scores");
  int y = in.y;
  const int colX[5] = {in.x, in.x + 100, in.x + 180, in.x + 260, in.x + 340};
  const char* heads[5] = {"Hand", "You", "W", "N", "E"};
  for (int k = 0; k < 5; ++k) text(UI_12_FONT_ID, colX[k], y, heads[k], true, true);
  y += rowH;
  renderer.fillRect(in.x, y, in.width, 2, true);
  y += 4;
  const int skipped = match.handNumber - shownHands;
  char buf[16];
  if (skipped > 0) {
    snprintf(buf, sizeof buf, "... %d earlier", skipped);
    text(UI_10_FONT_ID, in.x, y, buf);
    y += rowH;
  }
  for (int i = 0; i < shownHands; ++i) {
    const int h = skipped + i;
    snprintf(buf, sizeof buf, "%d", h + 1);
    text(UI_12_FONT_ID, colX[0], y, buf);
    for (int s = 0; s < 4; ++s) {
      snprintf(buf, sizeof buf, "%d", h < 40 ? match.history[h][s] : 0);
      text(UI_12_FONT_ID, colX[s + 1], y, buf);
    }
    y += rowH;
  }
  if (match.handNumber == 0) {
    text(UI_12_FONT_ID, in.x, y, "No hands finished yet");
    y += rowH;
  }
  renderer.fillRect(in.x, y, in.width, 2, true);
  y += 4;
  text(UI_12_FONT_ID, colX[0], y, "Total", true, true);
  for (int s = 0; s < 4; ++s) {
    snprintf(buf, sizeof buf, "%d", match.totals[s]);
    text(UI_12_FONT_ID, colX[s + 1], y, buf, true, true);
  }
  y += rowH;
  if (phase == Phase::Playing || phase == Phase::Passing) {
    text(UI_12_FONT_ID, colX[0], y, "This");
    for (int s = 0; s < 4; ++s) {
      snprintf(buf, sizeof buf, "+%d", hand.pts[s]);
      text(UI_12_FONT_ID, colX[s + 1], y, buf);
    }
    y += rowH;
  }
  snprintf(buf, sizeof buf, "Ends at %d", match.target);
  text(UI_10_FONT_ID, in.x, y + 6, buf);
}

void HeartsActivity::drawHandOver() {
  char heading[32];
  if (match.isOver()) {
    snprintf(heading, sizeof heading, "Final hand");
  } else {
    snprintf(heading, sizeof heading, "Hand %d done", match.handNumber);
  }
  const int m = hand.moonShooter();
  const int rowH = fontH() + 4;
  const Rect in = panel(420, 110 + rowH * 4 + (m >= 0 ? rowH : 0), heading);
  int y = in.y;
  if (m >= 0) {
    char mb[48];
    snprintf(mb, sizeof mb, "%s shot the moon!", m == 0 ? "You" : cards::SEAT_NAMES[m]);
    textCentered(UI_12_FONT_ID, Rect{in.x, y, in.width, rowH}, mb, true, true);
    y += rowH;
  }
  char buf[24];
  for (int s = 0; s < 4; ++s) {
    text(UI_12_FONT_ID, in.x, y, cards::SEAT_NAMES[s], true, true);
    snprintf(buf, sizeof buf, "+%d", lastScores[s]);
    text(UI_12_FONT_ID, in.x + 200, y, buf, true, true);
    snprintf(buf, sizeof buf, "= %d", match.totals[s]);
    textRight(UI_12_FONT_ID, in.x + in.width, y, buf);
    y += rowH;
  }
  textCentered(UI_10_FONT_ID, Rect{in.x, y + 8, in.width, 20}, match.isOver() ? "Select: see results" : "Select: next hand");
}

void HeartsActivity::drawGameOver() {
  const int w = match.winner();
  char heading[32];
  snprintf(heading, sizeof heading, "%s win%s", w == 0 ? "You" : cards::SEAT_NAMES[w], w == 0 ? "!" : "s");
  int order[4] = {0, 1, 2, 3};
  for (int i = 1; i < 4; ++i) {
    for (int j = i; j > 0 && match.totals[order[j]] < match.totals[order[j - 1]]; --j) {
      const int t = order[j];
      order[j] = order[j - 1];
      order[j - 1] = t;
    }
  }
  const int rowH = fontH() + 4;
  const Rect in = panel(400, 110 + rowH * 4, heading);
  int y = in.y;
  char buf[24];
  for (int i = 0; i < 4; ++i) {
    const int s = order[i];
    snprintf(buf, sizeof buf, "%d.  %s", i + 1, cards::SEAT_NAMES[s]);
    text(UI_12_FONT_ID, in.x, y, buf, true, s == 0);
    snprintf(buf, sizeof buf, "%d", match.totals[s]);
    textRight(UI_12_FONT_ID, in.x + in.width, y, buf, true, true);
    y += rowH;
  }
  textCentered(UI_10_FONT_ID, Rect{in.x, y + 8, in.width, 20}, "Select: new game  |  Back: menu");
}
