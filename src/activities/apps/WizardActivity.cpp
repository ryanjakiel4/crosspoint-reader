#include "WizardActivity.h"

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
constexpr unsigned long HOLD_MS = 1100, BOT_MS = 420, BID_MS = 550;
}  // namespace

void WizardActivity::onEnter() {
  X3AppActivity::onEnter();
  phase = Phase::Title;
  titleRow = 0;
}

const char* WizardActivity::trumpText() const {
  if (round.dealerPicksTrump) return "dealer picks";
  return round.trump < 0 ? "no trump" : cards::suitName(round.trump);
}

const char* WizardActivity::subtitle() const {
  if (phase == Phase::Title) return "Bid exactly, then make it";
  snprintf(subtitleBuf, sizeof subtitleBuf, "Round %d of %d  |  trump: %s  |  you %d", round.number, match.rounds,
           trumpText(), match.totals[0]);
  return subtitleBuf;
}

X3AppActivity::SoftKeys WizardActivity::softKeys() const {
  if (overlay == Overlay::Menu) return {"", "", "Up", "Down", "Choose", "Resume"};
  if (overlay == Overlay::Scores) return {"", "", "", "", "Close", "Menu"};
  switch (phase) {
    case Phase::Title:
      return {titleRow == 1 ? "< Change" : "", titleRow == 1 ? "Change >" : "", "Up", "Down", "Choose", "Exit"};
    case Phase::TrumpPick:
      return {"< Suit", "Suit >", "Scores", "", "Confirm", "Menu"};
    case Phase::Bidding:
      if (myBidTurn()) return {"< Less", "More >", "Scores", "", "Bid", "Menu"};
      return {"< Card", "Card >", "Scores", byRank ? "By suit" : "By rank", "", "Menu"};
    case Phase::Playing:
      return {
          "< Card", "Card >", "Scores", byRank ? "By suit" : "By rank", myTurn() ? "Play" : (trickHeld ? "Next" : ""),
          "Menu"};
    case Phase::RoundOver:
      return {"", "", "Scores", "", match.isOver() ? "Results" : "Next round", "Menu"};
    default:
      return {"", "", "Scores", "", "New game", "Menu"};
  }
}

// ---- Input ----

void WizardActivity::handleInput() {
  if (overlay != Overlay::None) {
    pressOverlay();
    return;
  }
  switch (phase) {
    case Phase::Title:
      pressTitle();
      break;
    case Phase::TrumpPick:
      if (keys.repeat(K::B1) || keys.repeat(K::B2)) {
        trumpPick = (trumpPick + (keys.repeat(K::B2) ? 1 : 3)) & 3;
        refreshWhole();
      } else if (keys.pressed(K::S1)) {
        round.setTrump(trumpPick);
        beginBidding();
      } else {
        pressCommon();
      }
      break;
    case Phase::Bidding:
      if (myBidTurn()) {
        if (keys.repeat(K::B1)) {
          if (bidValue > 0) --bidValue;
          refreshWhole();
        } else if (keys.repeat(K::B2)) {
          if (bidValue < round.number) ++bidValue;
          refreshWhole();
        } else if (keys.pressed(K::S1)) {
          makeBid(bidValue, 0);
        } else {
          pressCommon();
        }
      } else {
        pressHand();
      }
      tick();
      break;
    case Phase::Playing:
      pressHand();
      tick();
      break;
    case Phase::RoundOver:
      if (keys.pressed(K::S1)) {
        nextRound();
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

void WizardActivity::pressCommon() {
  if (keys.pressed(K::B3)) {
    overlay = Overlay::Scores;
    refreshWhole();
  }
  if (keys.released(K::S2)) {
    menuRow = 0;
    overlay = Overlay::Menu;
    refreshWhole();
  }
}

void WizardActivity::pressOverlay() {
  if (overlay == Overlay::Scores) {
    if (keys.pressed(K::S1) || keys.pressed(K::B3)) {
      overlay = Overlay::None;
      refreshWhole();
    } else if (keys.released(K::S2)) {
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
  } else if (keys.released(K::S2)) {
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

void WizardActivity::pressTitle() {
  if (keys.repeat(K::B3)) {
    titleRow = (titleRow + 2) % 3;
  } else if (keys.repeat(K::B4)) {
    titleRow = (titleRow + 1) % 3;
  } else if (keys.pressed(K::B1) || keys.pressed(K::B2)) {
    if (titleRow == 1) roundsIndex = (roundsIndex + (keys.pressed(K::B2) ? 1 : 2)) % 3;
  } else if (keys.pressed(K::S1)) {
    if (titleRow == 0) {
      startGame();
      return;
    }
    if (titleRow == 2) {
      finish();
      return;
    }
    roundsIndex = (roundsIndex + 1) % 3;
  } else if (keys.released(K::S2)) {
    finish();
    return;
  } else {
    return;
  }
  refreshWhole();
}

void WizardActivity::pressHand() {
  if (keys.repeat(K::B1) || keys.repeat(K::B2)) {
    moveCursor(keys.repeat(K::B2) ? 1 : -1);
    const Rect r = handRect();
    refreshRect(r.x, r.y, r.width, r.height);
    return;
  }
  if (keys.pressed(K::S1)) {
    if (trickHeld) {
      skipHold = true;
    } else {
      playSelected();
    }
    return;
  }
  if (keys.pressed(K::B4)) {
    byRank = !byRank;
    setHand(round.hands[0]);
    const Rect r = handRect();
    refreshRect(r.x, r.y, r.width, r.height);
    return;
  }
  pressCommon();
}

// ---- Flow ----

void WizardActivity::startGame() {
  match = wizard::Match{};
  match.rounds = roundsSetting();
  overlay = Overlay::None;
  dealRound();
}

void WizardActivity::nextRound() {
  if (match.isOver()) {
    phase = Phase::GameOver;
    refreshWhole();
    return;
  }
  dealRound();
}

void WizardActivity::dealRound() {
  round.deal(match.roundNumber + 1, match.dealer, esp_random());
  trickHeld = false;
  skipHold = false;
  cursor = 0;
  setHand(round.hands[0]);
  if (round.dealerPicksTrump) {
    if (round.dealer == 0) {
      phase = Phase::TrumpPick;
      trumpPick = wizard::ai::chooseTrump(round.hands[0]);
      snprintf(message, sizeof message, "A Wizard turned up: you pick trump");
      refreshWhole();
      return;
    }
    round.setTrump(wizard::ai::chooseTrump(round.hands[round.dealer]));
    snprintf(message, sizeof message, "%s picked %s as trump", cards::SEAT_NAMES[round.dealer],
             cards::suitName(round.trump));
    beginBidding();
    return;
  }
  snprintf(message, sizeof message, "%s deal%s  |  %d card%s",
           round.dealer == 0 ? "You" : cards::SEAT_NAMES[round.dealer], round.dealer == 0 ? "" : "s", round.number,
           round.number == 1 ? "" : "s");
  beginBidding();
}

void WizardActivity::beginBidding() {
  phase = Phase::Bidding;
  scheduleBids();
  refreshWhole();
}

void WizardActivity::scheduleBids() {
  if (phase != Phase::Bidding || !round.isBidding()) return;
  if (round.turn == 0) {
    bidValue = wizard::ai::chooseBid(round, 0);
    snprintf(message, sizeof message, "Your bid  |  suggested %d", bidValue);
    return;
  }
  botAt = millis() + BID_MS;
}

void WizardActivity::makeBid(const int tricks, const int seat) {
  round.bid(tricks);
  snprintf(message, sizeof message, "%s bid%s %d", seat == 0 ? "You" : cards::SEAT_NAMES[seat], seat == 0 ? "" : "s",
           tricks);
  if (round.isBidding()) {
    scheduleBids();
    refreshWhole();
    return;
  }
  phase = Phase::Playing;
  const int total = round.bidTotal();
  snprintf(message, sizeof message, "Bids total %d of %d  |  %s", total, round.number,
           round.turn == 0 ? "your lead" : cards::SEAT_NAMES[round.turn]);
  if (round.turn != 0) strlcat(message, " leads", sizeof message);
  schedule();
  refreshWhole();
}

void WizardActivity::playSelected() {
  if (!myTurn()) return;
  const Card c = cursorCard();
  if (!c.valid()) return;
  if (!round.legal(0).contains(c)) {
    snprintf(message, sizeof message, "You must follow %s (or play a Wizard/Jester)",
             cards::suitName(round.trick.ledSuit()));
    const Rect r = tableRect();
    refreshRect(r.x, r.y, r.width, r.height);
    return;
  }
  commit(c);
}

void WizardActivity::commit(const Card c) {
  const int seat = round.turn;
  const int w = round.play(c);
  if (seat == 0) setHand(round.hands[0]);
  if (w >= 0) {
    shownTrick = round.lastTrick;
    shownWinner = w;
    trickHeld = true;
    skipHold = false;
    holdUntil = millis() + HOLD_MS;
    snprintf(message, sizeof message, "%s take%s it (%d of %d bid)", w == 0 ? "You" : cards::SEAT_NAMES[w],
             w == 0 ? "" : "s", round.won[w], round.bids[w]);
  } else {
    if (round.turn == 0) {
      const int led = round.trick.ledSuit();
      if (led >= 0) {
        snprintf(message, sizeof message, "Your turn (%s led)", cards::suitName(led));
      } else {
        snprintf(message, sizeof message, round.trick.wizardLed() ? "Wizard led: play anything" : "Your turn");
      }
    } else {
      snprintf(message, sizeof message, "%s...", cards::SEAT_NAMES[round.turn]);
    }
    schedule();
  }
  refreshWhole();
}

void WizardActivity::collect() {
  trickHeld = false;
  if (round.isOver()) {
    endRound();
    return;
  }
  if (round.turn == 0) {
    snprintf(message, sizeof message, "Your lead");
  } else {
    snprintf(message, sizeof message, "%s leads", cards::SEAT_NAMES[round.turn]);
  }
  schedule();
  refreshWhole();
}

void WizardActivity::endRound() {
  match.record(round);
  const int sc = wizard::Round::score(round.bids[0], round.won[0]);
  if (round.bids[0] == round.won[0]) {
    snprintf(message, sizeof message, "Made it: +%d", sc);
  } else {
    snprintf(message, sizeof message, "Missed by %d: %d",
             round.bids[0] > round.won[0] ? round.bids[0] - round.won[0] : round.won[0] - round.bids[0], sc);
  }
  phase = Phase::RoundOver;
  refreshWhole();
}

void WizardActivity::schedule() {
  if (phase != Phase::Playing || round.isOver() || trickHeld) return;
  if (round.turn == 0) {
    focusLegal();
    return;
  }
  botAt = millis() + BOT_MS;
}

void WizardActivity::focusLegal() {
  const Set legal = round.legal(0);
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
  const int led = round.trick.ledSuit();
  if (led >= 0) {
    snprintf(message, sizeof message, "Your turn (%s led)", cards::suitName(led));
  } else if (round.trick.count == 0) {
    snprintf(message, sizeof message, "Your lead");
  } else {
    snprintf(message, sizeof message, "Your turn: play anything");
  }
}

void WizardActivity::tick() {
  if (overlay != Overlay::None) return;
  const unsigned long now = millis();
  if (phase == Phase::Bidding) {
    if (round.isBidding() && round.turn != 0 && static_cast<long>(now - botAt) >= 0) {
      const int seat = round.turn;
      makeBid(wizard::ai::chooseBid(round, seat), seat);
    }
    return;
  }
  if (phase != Phase::Playing) return;
  if (trickHeld) {
    if (skipHold || static_cast<long>(now - holdUntil) >= 0) collect();
    return;
  }
  if (round.turn != 0 && !round.isOver() && static_cast<long>(now - botAt) >= 0) {
    commit(wizard::ai::choosePlay(round, round.turn));
  }
}

// ---- Drawing ----

void WizardActivity::seatLine(const int s, char* out, const int cap) const {
  if (round.bids[s] < 0) {
    snprintf(out, cap, "%s  |  %d", round.isBidding() && round.turn == s ? "bidding..." : "bid -", match.totals[s]);
    return;
  }
  snprintf(out, cap, "bid %d won %d  |  %d", round.bids[s], round.won[s], match.totals[s]);
}

void WizardActivity::draw() {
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
      if (phase == Phase::RoundOver) drawRoundOver();
      if (phase == Phase::GameOver) drawGameOver();
      break;
  }
}

void WizardActivity::drawTitle() {
  const Rect c = content();
  const int y0 = c.y + 20;
  cards::drawLabelCard(renderer, "W", "Wiz", 126, y0, 84, 118);
  cards::drawCard(renderer, Card{14, cards::Diamonds}, 198, y0 - 8, 84, 118);
  cards::drawLabelCard(renderer, "J", "Jest", 270, y0, 84, 118);
  int y = y0 + 130;
  textCentered(NOTOSANS_18_FONT_ID, Rect{0, y, W, 40}, "Wizard", true, true);
  y += 48;
  textCentered(UI_12_FONT_ID, Rect{0, y, W, fontH()}, "Round n deals n cards. Bid your tricks exactly.");
  y += fontH() + 2;
  textCentered(UI_12_FONT_ID, Rect{0, y, W, fontH()}, "Wizards always win, Jesters always lose.");
  y += fontH() + 20;
  char v[8];
  snprintf(v, sizeof v, "%d", roundsSetting());
  drawMenuRow(Rect{36, y, W - 72, 44}, "Start game", nullptr, titleRow == 0);
  drawMenuRow(Rect{36, y + 56, W - 72, 44}, "Rounds", v, titleRow == 1);
  drawMenuRow(Rect{36, y + 112, W - 72, 44}, "Exit to home", nullptr, titleRow == 2);
  y += 180;
  textCentered(UI_10_FONT_ID, Rect{0, y, W, 20}, "Exact bid: 20 + 10 per trick. Off by n: -10 x n.");
  textCentered(UI_10_FONT_ID, Rect{0, y + 22, W, 20}, "The card after the deal sets trump; a Jester means none,");
  textCentered(UI_10_FONT_ID, Rect{0, y + 44, W, 20}, "a Wizard lets the dealer choose. Follow suit if you can.");
}

void WizardActivity::drawTrumpCorner() {
  const int t = top();
  const int x = 22, y = t + 8, w = 50, h = 70;
  if (round.dealerPicksTrump) {
    cards::drawLabelCard(renderer, "W", "", x, y, w, h);
  } else if (round.trumpCard.valid() && !wizard::isSpecial(round.trumpCard)) {
    cards::drawCard(renderer, round.trumpCard, x, y, w, h);
  } else if (round.trump >= 0) {
    // Dealer-chosen trump after a Wizard: show the suit alone.
    cards::drawEmptySlot(renderer, x, y, w, h);
    cards::drawSuit(renderer, round.trump, x + w / 2, y + h / 2, 30, true);
  } else {
    cards::drawEmptySlot(renderer, x, y, w, h);
    textCentered(UI_10_FONT_ID, Rect{x, y + h / 2 - 10, w, 20}, "none");
  }
  textCentered(UI_10_FONT_ID, Rect{x - 10, y + h + 2, w + 20, 20}, "trump", true, true);
}

void WizardActivity::drawTable() {
  char lines[4][28];
  const char* linePtrs[4];
  for (int s = 0; s < 4; ++s) {
    seatLine(s, lines[s], sizeof lines[s]);
    linePtrs[s] = lines[s];
  }
  const bool playingTurn = phase == Phase::Playing && !trickHeld && !round.isOver();
  const bool biddingTurn = phase == Phase::Bidding && round.isBidding();
  const int active = playingTurn || biddingTurn ? round.turn : -1;
  drawPlates(cards::SEAT_NAMES, linePtrs, active == 0 ? -1 : active);
  drawTrumpCorner();
  switch (phase) {
    case Phase::TrumpPick:
      drawTrumpPickPanel();
      break;
    case Phase::Bidding:
      if (myBidTurn()) {
        drawBidPanel();
      } else {
        drawBidsSoFar();
      }
      break;
    default:
      if (trickHeld) {
        for (int i = 0; i < shownTrick.count; ++i) {
          const int seat = shownTrick.seatAt(i);
          int cx, cy;
          trickCentre(seat, cx, cy);
          cards::Style st;
          st.highlighted = seat == shownWinner;
          drawAnyCard(shownTrick.played[i], cx - TRICK_W / 2, cy - TRICK_H / 2, TRICK_W, TRICK_H, st);
        }
      } else {
        for (int i = 0; i < round.trick.count; ++i) {
          const int seat = round.trick.seatAt(i);
          int cx, cy;
          trickCentre(seat, cx, cy);
          drawAnyCard(round.trick.played[i], cx - TRICK_W / 2, cy - TRICK_H / 2, TRICK_W, TRICK_H, cards::Style{});
        }
      }
      break;
  }
  drawMessage();
  drawYourPlate(lines[0], active == 0, phase == Phase::Bidding ? "your bid" : "your turn");
  const bool showCursor = phase == Phase::Playing || (phase == Phase::Bidding && !myBidTurn());
  drawHand(showCursor, Set{}, myTurn(), myTurn() ? round.legal(0) : Set{}, Set{}, false);
}

void WizardActivity::drawTrumpPickPanel() {
  const Rect in = centrePanel(300, 150, "Pick trump");
  const int cell = 56;
  const int x0 = in.x + (in.width - 4 * cell - 3 * 10) / 2;
  for (int s = 0; s < 4; ++s) {
    const int x = x0 + s * (cell + 10);
    renderer.fillRect(x, in.y, cell, cell, s == trumpPick);
    renderer.drawRect(x, in.y, cell, cell, 2, true);
    cards::drawSuit(renderer, s, x + cell / 2, in.y + cell / 2, 30, s != trumpPick);
  }
  textCentered(UI_10_FONT_ID, Rect{in.x, in.y + cell + 8, in.width, 20}, cards::suitName(trumpPick), true, true);
  textCentered(UI_10_FONT_ID, Rect{in.x, in.y + cell + 30, in.width, 20}, "Side keys choose  |  Select confirms");
}

void WizardActivity::drawBidPanel() {
  const Rect in = centrePanel(300, 170, "Your bid");
  char buf[40];
  snprintf(buf, sizeof buf, "%d", bidValue);
  textCentered(NOTOSANS_18_FONT_ID, Rect{in.x, in.y, in.width, 48}, buf, true, true);
  snprintf(buf, sizeof buf, "%d card%s this round", round.number, round.number == 1 ? "" : "s");
  textCentered(UI_10_FONT_ID, Rect{in.x, in.y + 54, in.width, 20}, buf);
  snprintf(buf, sizeof buf, "Bids so far total %d", round.bidTotal());
  textCentered(UI_10_FONT_ID, Rect{in.x, in.y + 76, in.width, 20}, buf);
  textCentered(UI_10_FONT_ID, Rect{in.x, in.y + 100, in.width, 20}, "Side keys change  |  Select bids");
}

void WizardActivity::drawBidsSoFar() {
  const Rect in = centrePanel(260, 150, "Bids");
  int y = in.y;
  for (int k = 0; k < 4; ++k) {
    const int s = (round.dealer + 1 + k) & 3;
    char lb[8] = "-";
    if (round.bids[s] >= 0) snprintf(lb, sizeof lb, "%d", round.bids[s]);
    text(UI_12_FONT_ID, in.x + 10, y, cards::SEAT_NAMES[s], true, s == 0);
    textRight(UI_12_FONT_ID, in.x + in.width - 10, y, lb, true, true);
    y += fontH() + 2;
  }
}

void WizardActivity::drawScores() {
  const int rowH = fontH() + 2;
  const int shownRounds = match.roundNumber < 10 ? match.roundNumber : 10;
  const Rect in = panel(440, 110 + rowH * (shownRounds + 3), "Scores");
  int y = in.y;
  const int colX[5] = {in.x, in.x + 100, in.x + 180, in.x + 260, in.x + 340};
  const char* heads[5] = {"Round", "You", "W", "N", "E"};
  for (int k = 0; k < 5; ++k) text(UI_12_FONT_ID, colX[k], y, heads[k], true, true);
  y += rowH;
  renderer.fillRect(in.x, y, in.width, 2, true);
  y += 4;
  const int skipped = match.roundNumber - shownRounds;
  char buf[16];
  for (int i = 0; i < shownRounds; ++i) {
    const int r = skipped + i;
    snprintf(buf, sizeof buf, "%d", r + 1);
    text(UI_12_FONT_ID, colX[0], y, buf);
    for (int s = 0; s < 4; ++s) {
      snprintf(buf, sizeof buf, "%d", match.history[r][s]);
      text(UI_12_FONT_ID, colX[s + 1], y, buf);
    }
    y += rowH;
  }
  if (match.roundNumber == 0) {
    text(UI_12_FONT_ID, in.x, y, "No rounds finished yet");
    y += rowH;
  }
  renderer.fillRect(in.x, y, in.width, 2, true);
  y += 4;
  text(UI_12_FONT_ID, colX[0], y, "Total", true, true);
  for (int s = 0; s < 4; ++s) {
    snprintf(buf, sizeof buf, "%d", match.totals[s]);
    text(UI_12_FONT_ID, colX[s + 1], y, buf, true, true);
  }
}

void WizardActivity::drawRoundOver() {
  char heading[32];
  snprintf(heading, sizeof heading, "Round %d done", match.roundNumber);
  const int rowH = fontH() + 4;
  const Rect in = panel(440, 110 + rowH * 4, heading);
  int y = in.y;
  char buf[40];
  for (int s = 0; s < 4; ++s) {
    text(UI_12_FONT_ID, in.x, y, cards::SEAT_NAMES[s], true, s == 0);
    snprintf(buf, sizeof buf, "bid %d, won %d", round.bids[s], round.won[s]);
    text(UI_12_FONT_ID, in.x + 90, y, buf);
    snprintf(buf, sizeof buf, "%+d = %d", wizard::Round::score(round.bids[s], round.won[s]), match.totals[s]);
    textRight(UI_12_FONT_ID, in.x + in.width, y, buf, true, true);
    y += rowH;
  }
  textCentered(UI_10_FONT_ID, Rect{in.x, y + 8, in.width, 20}, match.isOver() ? "Select: see results" : "Select: next round");
}

void WizardActivity::drawGameOver() {
  const int w = match.leader();
  char heading[32];
  snprintf(heading, sizeof heading, "%s win%s", w == 0 ? "You" : cards::SEAT_NAMES[w], w == 0 ? "!" : "s");
  int order[4] = {0, 1, 2, 3};
  for (int i = 1; i < 4; ++i) {
    for (int j = i; j > 0 && match.totals[order[j]] > match.totals[order[j - 1]]; --j) {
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
