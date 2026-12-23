#include "SpadesActivity.h"

#include <Arduino.h>
#include <esp_random.h>

#include <cstdio>
#include <cstring>

#include "fontIds.h"

using cards::Card;
using cards::Set;
using K = AppInput;

namespace {
const char* const MENU_ITEMS[] = {"Resume", "Table & bids", "New game", "Exit to home"};
constexpr int MENU_COUNT = 4;
constexpr unsigned long HOLD_MS = 1100, BOT_MS = 420, BID_MS = 550;
const char* const NAMES[4] = {"You", "West", "North (partner)", "East"};
}  // namespace

void SpadesActivity::onEnter() {
  X3AppActivity::onEnter();
  phase = Phase::Title;
  titleRow = 0;
}

const char* SpadesActivity::subtitle() const {
  if (phase == Phase::Title) return "You + North vs West + East";
  const auto& t = match.teams;
  if (hand.isBidding() || phase == Phase::BlindOffer) {
    snprintf(subtitleBuf, sizeof subtitleBuf, "US %d (%d bags)  |  THEM %d (%d bags)  |  to %d", t[0].score, t[0].bags,
             t[1].score, t[1].bags, match.target);
  } else {
    snprintf(subtitleBuf, sizeof subtitleBuf, "US %d  %d/%d  |  THEM %d  %d/%d  |  to %d", t[0].score,
             hand.teamTricks(0), hand.contract(0), t[1].score, hand.teamTricks(1), hand.contract(1), match.target);
  }
  return subtitleBuf;
}

X3AppActivity::SoftKeys SpadesActivity::softKeys() const {
  switch (overlay) {
    case Overlay::Menu:
      return {"", "", "Up", "Down", "Choose", "Resume"};
    case Overlay::Table:
    case Overlay::LastTrick:
      return {"", "", "", "", "Close", "Menu"};
    default:
      break;
  }
  switch (phase) {
    case Phase::Title:
      return {titleRow == 1 ? "< Change" : "", titleRow == 1 ? "Change >" : "", "Up", "Down", "Choose", "Exit"};
    case Phase::BlindOffer:
      return {"< Yes/No", "Yes/No >", "Table", "", "Confirm", "Menu"};
    case Phase::Bidding:
      if (myBidTurn()) return {"< Less", "More >", "Table", "", "Bid", "Menu"};
      return {"< Card", "Card >", "Table", byRank ? "By suit" : "By rank", "", "Menu"};
    case Phase::Playing:
      return {
          "< Card", "Card >", "Table", byRank ? "By suit" : "By rank", myTurn() ? "Play" : (trickHeld ? "Next" : ""),
          "Menu"};
    case Phase::HandOver:
      return {"", "", "Table", "", match.isOver() ? "Results" : "Next hand", "Menu"};
    default:
      return {"", "", "Table", "", "New game", "Menu"};
  }
}

// ---- Input ----

void SpadesActivity::handleInput() {
  if (overlay != Overlay::None) {
    pressOverlay();
    return;
  }
  switch (phase) {
    case Phase::Title:
      pressTitle();
      break;
    case Phase::BlindOffer:
      if (keys.pressed(K::B1) || keys.pressed(K::B2)) {
        blindYes = !blindYes;
        refreshWhole();
      } else if (keys.pressed(K::S1)) {
        blindChosen = blindYes;
        phase = Phase::Bidding;
        snprintf(message, sizeof message, "%s", blindChosen ? "Blind Nil: cards shown after bidding" : "Bidding");
        scheduleBids();
        refreshWhole();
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
          if (bidValue < 13) ++bidValue;
          refreshWhole();
        } else if (keys.pressed(K::S1)) {
          makeBid(spades::Bid{static_cast<int8_t>(bidValue), false}, 0);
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

void SpadesActivity::pressCommon() {
  if (keys.pressed(K::B3)) {
    overlay = Overlay::Table;
    refreshWhole();
  }
  if (keys.released(K::S2)) {
    menuRow = 0;
    overlay = Overlay::Menu;
    refreshWhole();
  }
}

void SpadesActivity::pressOverlay() {
  if (overlay == Overlay::Table || overlay == Overlay::LastTrick) {
    if (keys.pressed(K::S1) || keys.pressed(K::B3) || (overlay == Overlay::LastTrick && keys.released(K::B4))) {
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
        overlay = Overlay::Table;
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

void SpadesActivity::pressTitle() {
  if (keys.repeat(K::B3)) {
    titleRow = (titleRow + 2) % 3;
  } else if (keys.repeat(K::B4)) {
    titleRow = (titleRow + 1) % 3;
  } else if (keys.pressed(K::B1) || keys.pressed(K::B2)) {
    if (titleRow == 1) targetIndex = 1 - targetIndex;
  } else if (keys.pressed(K::S1)) {
    if (titleRow == 0) {
      startGame();
      return;
    }
    if (titleRow == 2) {
      finish();
      return;
    }
    targetIndex = 1 - targetIndex;
  } else if (keys.released(K::S2)) {
    finish();
    return;
  } else {
    return;
  }
  refreshWhole();
}

void SpadesActivity::pressHand() {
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
  if (keys.longPressed(K::B4)) {
    if (hand.hasLastTrick && phase == Phase::Playing) {
      overlay = Overlay::LastTrick;
      refreshWhole();
    }
    return;
  }
  if (keys.released(K::B4) && !keys.suppressedRelease(K::B4)) {
    byRank = !byRank;
    setHand(hand.hands[0]);
    const Rect r = handRect();
    refreshRect(r.x, r.y, r.width, r.height);
    return;
  }
  pressCommon();
}

// ---- Flow ----

void SpadesActivity::startGame() {
  match = spades::Match{};
  match.target = target();
  overlay = Overlay::None;
  dealHand();
}

void SpadesActivity::nextHand() {
  if (match.isOver()) {
    phase = Phase::GameOver;
    refreshWhole();
    return;
  }
  dealHand();
}

void SpadesActivity::dealHand() {
  hand.deal(match.dealer, esp_random());
  trickHeld = false;
  skipHold = false;
  cursor = 0;
  blindChosen = false;
  blindYes = false;
  setHand(hand.hands[0]);
  const char* dealerName = cards::SEAT_NAMES[match.dealer];
  if (match.blindNilAllowed(0)) {
    phase = Phase::BlindOffer;
    snprintf(message, sizeof message, "%s deals  |  your cards are face down", dealerName);
  } else {
    phase = Phase::Bidding;
    snprintf(message, sizeof message, "%s  |  bidding", match.dealer == 0 ? "You deal" : dealerName);
    scheduleBids();
  }
  refreshWhole();
}

void SpadesActivity::scheduleBids() {
  if (phase != Phase::Bidding || !hand.isBidding()) return;
  if (hand.turn == 0) {
    if (blindChosen) {
      makeBid(spades::Bid{0, true}, 0);
      return;
    }
    const spades::Bid s = spades::ai::chooseBid(hand, 0);
    bidValue = s.tricks;
    char lb[12];
    s.label(lb, sizeof lb);
    snprintf(message, sizeof message, "Your bid  |  suggested %s", lb);
    return;
  }
  botAt = millis() + BID_MS;
}

void SpadesActivity::makeBid(const spades::Bid b, const int seat) {
  hand.bid(b);
  char lb[12];
  b.label(lb, sizeof lb);
  snprintf(message, sizeof message, "%s bid%s %s", seat == 0 ? "You" : cards::SEAT_NAMES[seat], seat == 0 ? "" : "s",
           lb);
  if (hand.isBidding()) {
    scheduleBids();
    refreshWhole();
    return;
  }
  phase = Phase::Playing;
  snprintf(message, sizeof message, "Us %d vs them %d  |  %s", hand.contract(0), hand.contract(1),
           hand.turn == 0 ? "your lead" : cards::SEAT_NAMES[hand.turn]);
  if (hand.turn != 0) strlcat(message, " leads", sizeof message);
  schedule();
  refreshWhole();
}

void SpadesActivity::playSelected() {
  if (!myTurn()) return;
  const Card c = cursorCard();
  if (!c.valid()) return;
  if (!hand.legal(0).contains(c)) {
    if (hand.trick.ledSuit() >= 0) {
      snprintf(message, sizeof message, "You must follow %s", cards::suitName(hand.trick.ledSuit()));
    } else {
      snprintf(message, sizeof message, "Spades aren't broken yet");
    }
    const Rect r = tableRect();
    refreshRect(r.x, r.y, r.width, r.height);
    return;
  }
  commit(c);
}

void SpadesActivity::commit(const Card c) {
  const int seat = hand.turn;
  const bool wasBroken = hand.spadesBroken;
  const int w = hand.play(c);
  if (seat == 0) setHand(hand.hands[0]);
  if (w >= 0) {
    shownTrick = hand.lastTrick;
    shownWinner = w;
    trickHeld = true;
    skipHold = false;
    holdUntil = millis() + HOLD_MS;
    snprintf(message, sizeof message, "%s take%s it%s", w == 0 ? "You" : cards::SEAT_NAMES[w], w == 0 ? "" : "s",
             !wasBroken && hand.spadesBroken ? "  |  spades broken" : "");
  } else {
    if (!wasBroken && hand.spadesBroken) {
      snprintf(message, sizeof message, "%s break%s spades!", seat == 0 ? "You" : cards::SEAT_NAMES[seat],
               seat == 0 ? "" : "s");
    } else if (hand.turn == 0) {
      if (hand.trick.ledSuit() >= 0) {
        snprintf(message, sizeof message, "Your turn (%s led)", cards::suitName(hand.trick.ledSuit()));
      } else {
        snprintf(message, sizeof message, "Your lead");
      }
    } else {
      snprintf(message, sizeof message, "%s...", cards::SEAT_NAMES[hand.turn]);
    }
    schedule();
  }
  refreshWhole();
}

void SpadesActivity::collect() {
  trickHeld = false;
  if (hand.isOver()) {
    endHand();
    return;
  }
  if (hand.turn == 0) {
    snprintf(message, sizeof message, "Your lead");
  } else {
    snprintf(message, sizeof message, "%s leads", cards::SEAT_NAMES[hand.turn]);
  }
  schedule();
  refreshWhole();
}

void SpadesActivity::endHand() {
  match.record(hand, lastResults);
  const auto& r = lastResults[0];
  if (r.made) {
    snprintf(message, sizeof message, "We made %d", r.contract);
  } else {
    snprintf(message, sizeof message, "We were set");
  }
  phase = Phase::HandOver;
  refreshWhole();
}

void SpadesActivity::schedule() {
  if (phase != Phase::Playing || hand.isOver() || trickHeld) return;
  if (hand.turn == 0) {
    focusLegal();
    return;
  }
  botAt = millis() + BOT_MS;
}

void SpadesActivity::focusLegal() {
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
  if (hand.trick.ledSuit() >= 0) {
    snprintf(message, sizeof message, "Your turn (%s led)", cards::suitName(hand.trick.ledSuit()));
  } else {
    snprintf(message, sizeof message, "Your lead");
  }
}

void SpadesActivity::tick() {
  if (overlay != Overlay::None) return;
  const unsigned long now = millis();
  if (phase == Phase::Bidding) {
    if (hand.isBidding() && hand.turn != 0 && static_cast<long>(now - botAt) >= 0) {
      const int seat = hand.turn;
      makeBid(spades::ai::chooseBid(hand, seat), seat);
    }
    return;
  }
  if (phase != Phase::Playing) return;
  if (trickHeld) {
    if (skipHold || static_cast<long>(now - holdUntil) >= 0) collect();
    return;
  }
  if (hand.turn != 0 && !hand.isOver() && static_cast<long>(now - botAt) >= 0) {
    commit(spades::ai::choosePlay(hand, hand.turn));
  }
}

// ---- Drawing ----

void SpadesActivity::seatLine(const int s, char* out, const int cap) const {
  const spades::Bid b = hand.bids[s];
  if (!b.made()) {
    snprintf(out, cap, "%s", hand.isBidding() && hand.turn == s ? "bidding..." : "bid -");
    return;
  }
  char sl[8];
  b.shortLabel(sl, sizeof sl);
  snprintf(out, cap, "bid %s  |  won %d", sl, hand.won[s]);
}

void SpadesActivity::draw() {
  if (phase == Phase::Title) {
    drawTitle();
    return;
  }
  drawTable();
  switch (overlay) {
    case Overlay::Menu:
      drawMenuPanel("Paused", MENU_ITEMS, MENU_COUNT, menuRow);
      break;
    case Overlay::Table:
      drawTableOverlay();
      break;
    case Overlay::LastTrick:
      drawLastTrick();
      break;
    default:
      if (phase == Phase::HandOver) drawHandOver();
      if (phase == Phase::GameOver) drawGameOver();
      break;
  }
}

void SpadesActivity::drawTitle() {
  const Rect c = content();
  const int y0 = c.y + 20;
  cards::drawCard(renderer, Card{14, cards::Spades}, 126, y0, 84, 118);
  cards::drawCard(renderer, Card{13, cards::Spades}, 198, y0 - 8, 84, 118);
  cards::drawCard(renderer, Card{2, cards::Spades}, 270, y0, 84, 118);
  int y = y0 + 130;
  textCentered(NOTOSANS_18_FONT_ID, Rect{0, y, W, 40}, "Spades", true, true);
  y += 48;
  textCentered(UI_12_FONT_ID, Rect{0, y, W, fontH()}, "You + North vs West + East.");
  y += fontH() + 2;
  textCentered(UI_12_FONT_ID, Rect{0, y, W, fontH()}, "Spades are trump: bid, then make it.");
  y += fontH() + 20;
  char v[8];
  snprintf(v, sizeof v, "%d", target());
  drawMenuRow(Rect{36, y, W - 72, 44}, "Start game", nullptr, titleRow == 0);
  drawMenuRow(Rect{36, y + 56, W - 72, 44}, "Game to", v, titleRow == 1);
  drawMenuRow(Rect{36, y + 112, W - 72, 44}, "Exit to home", nullptr, titleRow == 2);
  y += 180;
  textCentered(UI_10_FONT_ID, Rect{0, y, W, 20}, "10 per bid trick, +1 per overtrick (bag). 10 bags cost 100.");
  textCentered(UI_10_FONT_ID, Rect{0, y + 22, W, 20}, "Nil is +/-100, Blind Nil +/-200. Lose at -200.");
}

void SpadesActivity::drawTable() {
  char lines[4][28];
  const char* linePtrs[4];
  for (int s = 0; s < 4; ++s) {
    seatLine(s, lines[s], sizeof lines[s]);
    linePtrs[s] = lines[s];
  }
  const bool playingTurn = phase == Phase::Playing && !trickHeld && !hand.isOver();
  const bool biddingTurn = phase == Phase::Bidding && hand.isBidding();
  const int active = playingTurn || biddingTurn ? hand.turn : -1;
  drawPlates(NAMES, linePtrs, active == 0 ? -1 : active);
  switch (phase) {
    case Phase::BlindOffer:
      drawBlindPanel();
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
        drawTrick(shownTrick, shownWinner);
      } else {
        drawTrick(hand.trick, -1);
      }
      break;
  }
  drawMessage();
  drawYourPlate(lines[0], active == 0, phase == Phase::Bidding ? "your bid" : "your turn");
  const bool faceDown = phase == Phase::BlindOffer || (blindChosen && phase == Phase::Bidding);
  const bool showCursor = phase == Phase::Playing || (phase == Phase::Bidding && !myBidTurn() && !blindChosen);
  drawHand(showCursor, Set{}, myTurn(), myTurn() ? hand.legal(0) : Set{}, Set{}, faceDown);
}

void SpadesActivity::drawBlindPanel() {
  const Rect in = centrePanel(300, 150, "Blind Nil?");
  char buf[48];
  snprintf(buf, sizeof buf, "Behind by %d.", match.teams[1].score - match.teams[0].score);
  textCentered(UI_10_FONT_ID, Rect{in.x, in.y, in.width, 20}, buf);
  textCentered(UI_10_FONT_ID, Rect{in.x, in.y + 22, in.width, 20}, "Bid Nil unseen: +/-200.");
  drawMenuRow(Rect{in.x + 20, in.y + 50, (in.width - 50) / 2, 40}, "Yes", nullptr, blindYes);
  drawMenuRow(Rect{in.x + 30 + (in.width - 50) / 2, in.y + 50, (in.width - 50) / 2, 40}, "No", nullptr, !blindYes);
}

void SpadesActivity::drawBidPanel() {
  const Rect in = centrePanel(300, 170, "Your bid");
  char buf[32];
  if (bidValue == 0) {
    snprintf(buf, sizeof buf, "Nil");
  } else {
    snprintf(buf, sizeof buf, "%d", bidValue);
  }
  textCentered(NOTOSANS_18_FONT_ID, Rect{in.x, in.y, in.width, 48}, buf, true, true);
  const float est = spades::ai::estimateTricks(hand.hands[0]);
  snprintf(buf, sizeof buf, "Hand looks like %d.%d tricks", static_cast<int>(est), static_cast<int>(est * 10) % 10);
  textCentered(UI_10_FONT_ID, Rect{in.x, in.y + 54, in.width, 20}, buf);
  char pl[12];
  const spades::Bid pb = hand.bids[2];
  if (pb.made()) {
    pb.label(pl, sizeof pl);
    snprintf(buf, sizeof buf, "North bid %s", pl);
  } else {
    snprintf(buf, sizeof buf, "North bids after you");
  }
  textCentered(UI_10_FONT_ID, Rect{in.x, in.y + 76, in.width, 20}, buf);
  textCentered(UI_10_FONT_ID, Rect{in.x, in.y + 100, in.width, 20}, "Side keys change  |  Select bids");
}

void SpadesActivity::drawBidsSoFar() {
  const Rect in = centrePanel(260, 150, "Bids");
  int y = in.y;
  for (int k = 0; k < 4; ++k) {
    const int s = (hand.dealer + 1 + k) & 3;
    char lb[12] = "-";
    if (hand.bids[s].made()) hand.bids[s].label(lb, sizeof lb);
    text(UI_12_FONT_ID, in.x + 10, y, cards::SEAT_NAMES[s], true, s == 0 || s == 2);
    textRight(UI_12_FONT_ID, in.x + in.width - 10, y, lb, true, true);
    y += fontH() + 2;
  }
}

void SpadesActivity::drawTableOverlay() {
  const int rowH = fontH() + 2;
  const int shownHands = match.handNumber < 6 ? match.handNumber : 6;
  const Rect in = panel(440, 150 + rowH * (shownHands + 7), "Table & bids");
  int y = in.y;
  char buf[40];
  for (int s = 0; s < 4; ++s) {
    char lb[12] = "-";
    if (hand.bids[s].made()) hand.bids[s].label(lb, sizeof lb);
    snprintf(buf, sizeof buf, "%s: bid %s, won %d", NAMES[s], lb, hand.won[s]);
    text(UI_12_FONT_ID, in.x, y, buf);
    y += rowH;
  }
  renderer.fillRect(in.x, y + 2, in.width, 2, true);
  y += 8;
  text(UI_12_FONT_ID, in.x, y, "Hand", true, true);
  text(UI_12_FONT_ID, in.x + 180, y, "Us", true, true);
  text(UI_12_FONT_ID, in.x + 290, y, "Them", true, true);
  y += rowH;
  const int skipped = match.handNumber - shownHands;
  for (int i = 0; i < shownHands; ++i) {
    const int h = skipped + i;
    snprintf(buf, sizeof buf, "%d", h + 1);
    text(UI_12_FONT_ID, in.x, y, buf);
    snprintf(buf, sizeof buf, "%d", h < 40 ? match.history[h][0] : 0);
    text(UI_12_FONT_ID, in.x + 180, y, buf);
    snprintf(buf, sizeof buf, "%d", h < 40 ? match.history[h][1] : 0);
    text(UI_12_FONT_ID, in.x + 290, y, buf);
    y += rowH;
  }
  renderer.fillRect(in.x, y + 2, in.width, 2, true);
  y += 8;
  text(UI_12_FONT_ID, in.x, y, "Total", true, true);
  snprintf(buf, sizeof buf, "%d", match.teams[0].score);
  text(UI_12_FONT_ID, in.x + 180, y, buf, true, true);
  snprintf(buf, sizeof buf, "%d", match.teams[1].score);
  text(UI_12_FONT_ID, in.x + 290, y, buf, true, true);
  y += rowH;
  snprintf(buf, sizeof buf, "Bags: us %d, them %d  |  to %d", match.teams[0].bags, match.teams[1].bags, match.target);
  text(UI_10_FONT_ID, in.x, y + 4, buf);
}

void SpadesActivity::drawLastTrick() {
  const Rect in = panel(380, 200, "Last trick");
  const cards::Trick& t = hand.lastTrick;
  const int w = t.winningSeat(cards::Spades);
  const int cw = 62, ch = 88, gap = 14;
  const int x0 = in.x + (in.width - 4 * cw - 3 * gap) / 2;
  for (int i = 0; i < t.count; ++i) {
    const int seat = t.seatAt(i);
    cards::Style st;
    st.highlighted = seat == w;
    cards::drawCard(renderer, t.played[i], x0 + i * (cw + gap), in.y, cw, ch, st);
    textCentered(UI_10_FONT_ID, Rect{x0 + i * (cw + gap), in.y + ch + 4, cw, 20}, cards::SEAT_SHORT[seat], true,
                 seat == w);
  }
}

void SpadesActivity::drawHandOver() {
  char heading[32];
  snprintf(heading, sizeof heading, match.isOver() ? "Final hand" : "Hand %d done", match.handNumber);
  const int rowH = fontH() + 2;
  int lines = 0;
  for (int t = 0; t < 2; ++t) lines += lastResults[t].lineCount + 2;
  const Rect in = panel(440, 100 + rowH * lines, heading);
  int y = in.y;
  char buf[48];
  for (int t = 0; t < 2; ++t) {
    const auto& r = lastResults[t];
    snprintf(buf, sizeof buf, "%s: %+d  (total %d)", t == 0 ? "US" : "THEM", r.total(), match.teams[t].score);
    text(UI_12_FONT_ID, in.x, y, buf, true, true);
    y += rowH;
    for (int i = 0; i < r.lineCount; ++i) {
      text(UI_10_FONT_ID, in.x + 16, y, r.lines[i]);
      y += rowH;
    }
    y += rowH / 2;
  }
  textCentered(UI_10_FONT_ID, Rect{in.x, y, in.width, 20}, match.isOver() ? "Select: see results" : "Select: next hand");
}

void SpadesActivity::drawGameOver() {
  const int w = match.winner();
  const Rect in = panel(380, 170, w == 0 ? "You win!" : "They win");
  char buf[40];
  snprintf(buf, sizeof buf, "Us %d  |  Them %d", match.teams[0].score, match.teams[1].score);
  textCentered(UI_12_FONT_ID, Rect{in.x, in.y + 10, in.width, fontH()}, buf, true, true);
  snprintf(buf, sizeof buf, "%d hands", match.handNumber);
  textCentered(UI_12_FONT_ID, Rect{in.x, in.y + 10 + fontH() + 4, in.width, fontH()}, buf);
  textCentered(UI_10_FONT_ID, Rect{in.x, in.y + 80, in.width, 20}, "Select: new game  |  Back: menu");
}
