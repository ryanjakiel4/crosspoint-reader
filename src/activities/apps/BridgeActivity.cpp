#include "BridgeActivity.h"

#include <Arduino.h>
#include <esp_random.h>

#include <cstdio>
#include <cstring>

#include "X3AppsStore.h"
#include "fontIds.h"

using bridge::Call;
using cards::Card;
using cards::Set;
using K = AppInput;

namespace {
const char* const MENU_ITEMS[] = {"Resume", "Auction & scores", "New game", "Exit to home"};
constexpr int MENU_COUNT = 4;
constexpr unsigned long HOLD_MS = 1100, BOT_MS = 420, BID_MS = 550;
const char* const NAMES[4] = {"You", "West", "North (partner)", "East"};
const int DEAL_CHOICES[3] = {4, 8, 16};
}  // namespace

void BridgeActivity::onEnter() {
  X3AppActivity::onEnter();
  phase = Phase::Title;
  titleRow = 0;
}

void BridgeActivity::contractText(char* out, const int cap) const {
  if (deal.declarer < 0) {
    snprintf(out, cap, "no contract");
    return;
  }
  snprintf(out, cap, "%d%s by %s", deal.level, bridge::strainName(deal.strain), cards::SEAT_SHORT[deal.declarer]);
}

const char* BridgeActivity::subtitle() const {
  if (phase == Phase::Title) return "You + North vs West + East";
  char ct[24];
  contractText(ct, sizeof ct);
  const char* vul =
      deal.vulnerable == 0 ? "none" : (deal.vulnerable == 1 ? "NS" : (deal.vulnerable == 2 ? "EW" : "both"));
  if (phase == Phase::Bidding) {
    snprintf(subtitleBuf, sizeof subtitleBuf, "Deal %d of %d  |  vul %s  |  NS %d  EW %d", dealNumber, dealsSetting,
             vul, totals[0], totals[1]);
  } else {
    snprintf(subtitleBuf, sizeof subtitleBuf, "%s  |  NS %d  EW %d tricks  |  vul %s", ct, deal.won[0] + deal.won[2],
             deal.won[1] + deal.won[3], vul);
  }
  return subtitleBuf;
}

X3AppActivity::SoftKeys BridgeActivity::softKeys() const {
  if (overlay == Overlay::Menu) return {"", "", "Up", "Down", "Choose", "Resume"};
  if (overlay == Overlay::Auction) return {"", "", "", "", "Close", "Menu"};
  switch (phase) {
    case Phase::Title:
      return {titleRow == 1 ? "< Change" : "", titleRow == 1 ? "Change >" : "", "Up", "Down", "Choose", "Exit"};
    case Phase::Bidding:
      if (myBidTurn()) return {"< Call", "Call >", "Level -", "Level +", "Bid", "Menu"};
      return {"< Card", "Card >", "Auction", byRank ? "By suit" : "By rank", "", "Menu"};
    case Phase::Playing:
      return {"< Card",
              "Card >",
              "Auction",
              byRank ? "By suit" : "By rank",
              myPlayTurn() ? "Play" : (trickHeld ? "Next" : ""),
              "Menu"};
    case Phase::DealOver:
      return {"", "", "Auction", "", dealNumber >= dealsSetting ? "Results" : "Next deal", "Menu"};
    default:
      return {"", "", "Auction", "", "New game", "Menu"};
  }
}

// Legal calls: pass, then every bid above the current one.
int BridgeActivity::legalCallCount() const {
  int by;
  const Call h = deal.highestBid(by);
  return 1 + (35 - (h.rank() + 1));
}

Call BridgeActivity::callAt(const int i) const {
  if (i <= 0) return Call{};
  int by;
  const Call h = deal.highestBid(by);
  const int rank = h.rank() + i;
  return Call{static_cast<uint8_t>(rank / 5 + 1), static_cast<uint8_t>(rank % 5)};
}

// ---- Input ----

void BridgeActivity::handleInput() {
  if (overlay != Overlay::None) {
    pressOverlay();
    return;
  }
  switch (phase) {
    case Phase::Title:
      pressTitle();
      break;
    case Phase::Bidding:
      if (myBidTurn()) {
        pressBidding();
      } else {
        pressHand();
      }
      tick();
      break;
    case Phase::Playing:
      pressHand();
      tick();
      break;
    case Phase::DealOver:
      if (keys.pressed(K::S1)) {
        nextDeal();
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

void BridgeActivity::pressCommon() {
  if (keys.pressed(K::B3)) {
    overlay = Overlay::Auction;
    refreshWhole();
  }
  if (keys.released(K::S2)) {
    menuRow = 0;
    overlay = Overlay::Menu;
    refreshWhole();
  }
}

void BridgeActivity::pressOverlay() {
  if (overlay == Overlay::Auction) {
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
  } else if (keys.repeat(K::B4)) {
    menuRow = (menuRow + 1) % MENU_COUNT;
  } else if (keys.released(K::S2)) {
    overlay = Overlay::None;
  } else if (keys.pressed(K::S1)) {
    switch (menuRow) {
      case 0:
        overlay = Overlay::None;
        break;
      case 1:
        overlay = Overlay::Auction;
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
  } else {
    return;
  }
  refreshWhole();
}

void BridgeActivity::pressTitle() {
  if (keys.repeat(K::B3)) {
    titleRow = (titleRow + 2) % 3;
  } else if (keys.repeat(K::B4)) {
    titleRow = (titleRow + 1) % 3;
  } else if (keys.pressed(K::B1) || keys.pressed(K::B2)) {
    if (titleRow == 1) dealsIndex = (dealsIndex + (keys.pressed(K::B2) ? 1 : 2)) % 3;
  } else if (keys.pressed(K::S1)) {
    if (titleRow == 0) {
      startGame();
      return;
    }
    if (titleRow == 2) {
      finish();
      return;
    }
    dealsIndex = (dealsIndex + 1) % 3;
  } else if (keys.released(K::S2)) {
    finish();
    return;
  } else {
    return;
  }
  refreshWhole();
}

void BridgeActivity::pressBidding() {
  const int n = legalCallCount();
  if (keys.repeat(K::B1)) {
    callIndex = (callIndex + n - 1) % n;
  } else if (keys.repeat(K::B2)) {
    callIndex = (callIndex + 1) % n;
  } else if (keys.repeat(K::B3)) {
    callIndex = callIndex >= 5 ? callIndex - 5 : 0;
  } else if (keys.repeat(K::B4)) {
    callIndex = callIndex + 5 < n ? callIndex + 5 : n - 1;
  } else if (keys.pressed(K::S1)) {
    makeCall(callAt(callIndex), 0);
    return;
  } else {
    pressCommon();
    return;
  }
  refreshWhole();
}

void BridgeActivity::pressHand() {
  const bool onDummy = phase == Phase::Playing && myPlayTurn() && dummyTurn();
  if (keys.repeat(K::B1) || keys.repeat(K::B2)) {
    const int step = keys.repeat(K::B2) ? 1 : -1;
    if (onDummy) {
      const int n = deal.hands[deal.dummy()].count();
      if (n) dummyCursor = (dummyCursor + step + n) % n;
    } else {
      moveCursor(step);
    }
    refreshWhole();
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
    setHand(deal.hands[0]);
    refreshWhole();
    return;
  }
  pressCommon();
}

// ---- Flow ----

void BridgeActivity::startGame() {
  dealsSetting = DEAL_CHOICES[dealsIndex];
  dealNumber = 0;
  totals[0] = totals[1] = 0;
  overlay = Overlay::None;
  newDeal();
}

void BridgeActivity::newDeal() {
  ++dealNumber;
  deal.deal(dealNumber, (dealNumber + 2) & 3, esp_random());  // East deals first, like the other games
  trickHeld = false;
  skipHold = false;
  cursor = 0;
  dummyCursor = 0;
  callIndex = 0;
  setHand(deal.hands[0]);
  phase = Phase::Bidding;
  snprintf(message, sizeof message, "%s deal%s  |  %d points in your hand",
           deal.dealer == 0 ? "You" : cards::SEAT_NAMES[deal.dealer], deal.dealer == 0 ? "" : "s",
           bridge::ai::hcp(deal.hands[0]));
  if (deal.turn != 0) botAt = millis() + BID_MS;
  refreshWhole();
}

void BridgeActivity::nextDeal() {
  if (dealNumber >= dealsSetting) {
    phase = Phase::GameOver;
    refreshWhole();
    return;
  }
  newDeal();
}

void BridgeActivity::makeCall(const Call c, const int seat) {
  deal.makeCall(c);
  char lb[8];
  bridge::callLabel(c, lb, sizeof lb);
  snprintf(message, sizeof message, "%s: %s", seat == 0 ? "You" : cards::SEAT_NAMES[seat], lb);
  if (deal.bidding()) {
    if (deal.turn == 0) {
      callIndex = 0;
      snprintf(message, sizeof message, "Your call");
    } else {
      botAt = millis() + BID_MS;
    }
    refreshWhole();
    return;
  }
  if (deal.passedOut) {
    lastScore = 0;
    phase = Phase::DealOver;
    if (dealNumber <= 16) history[dealNumber - 1][0] = history[dealNumber - 1][1] = 0;
    snprintf(message, sizeof message, "Passed out: no score");
    refreshWhole();
    return;
  }
  startPlay();
}

void BridgeActivity::startPlay() {
  phase = Phase::Playing;
  char ct[24];
  contractText(ct, sizeof ct);
  if (deal.declarer == 0) {
    snprintf(message, sizeof message, "You declare %s. %s leads", ct, cards::SEAT_NAMES[deal.turn]);
  } else if (deal.declarer == 2) {
    snprintf(message, sizeof message, "North declares %s: you are dummy", ct);
  } else {
    snprintf(message, sizeof message, "%s declares %s. %s", ct, "", deal.turn == 0 ? "Your lead" : "");
    snprintf(message, sizeof message, "%s declares %s", cards::SEAT_NAMES[deal.declarer], ct);
  }
  schedule();
  refreshWhole();
}

void BridgeActivity::playSelected() {
  if (!myPlayTurn()) return;
  const int hand = deal.turn;
  Card c;
  if (dummyTurn()) {
    Card list[13];
    const int n = cards::sortedHand(deal.hands[hand], byRank, list);
    if (n == 0) return;
    if (dummyCursor >= n) dummyCursor = n - 1;
    c = list[dummyCursor];
  } else {
    c = cursorCard();
  }
  if (!c.valid()) return;
  if (!deal.legal(hand).contains(c)) {
    snprintf(message, sizeof message, "Must follow %s", cards::suitName(deal.trick.ledSuit()));
    refreshWhole();
    return;
  }
  commit(c);
}

void BridgeActivity::commit(const Card c) {
  const int seat = deal.turn;
  const int w = deal.play(c);
  if (seat == 0) setHand(deal.hands[0]);
  if (w >= 0) {
    shownTrick = deal.lastTrick;
    shownWinner = w;
    trickHeld = true;
    skipHold = false;
    holdUntil = millis() + HOLD_MS;
    snprintf(message, sizeof message, "%s take%s it  |  NS %d, EW %d", w == 0 ? "You" : cards::SEAT_NAMES[w],
             w == 0 ? "" : "s", deal.won[0] + deal.won[2], deal.won[1] + deal.won[3]);
  } else {
    if (iControl()) {
      snprintf(message, sizeof message, "%s", dummyTurn() ? "Play from dummy" : "Your turn");
    } else {
      snprintf(message, sizeof message, "%s...", cards::SEAT_NAMES[deal.controller(deal.turn)]);
    }
    schedule();
  }
  refreshWhole();
}

void BridgeActivity::collect() {
  trickHeld = false;
  if (deal.isOver()) {
    endDeal();
    return;
  }
  if (iControl()) {
    snprintf(message, sizeof message, "%s", dummyTurn() ? "Lead from dummy" : "Your lead");
  } else {
    snprintf(message, sizeof message, "%s leads", cards::SEAT_NAMES[deal.turn]);
  }
  schedule();
  refreshWhole();
}

void BridgeActivity::endDeal() {
  lastScore = deal.score();
  const int side = deal.declarer & 1;  // 0 NS, 1 EW
  int ns = 0, ew = 0;
  if (lastScore >= 0) {
    (side == 0 ? ns : ew) = lastScore;
  } else {
    (side == 0 ? ew : ns) = -lastScore;
  }
  totals[0] += ns;
  totals[1] += ew;
  if (dealNumber <= 16) {
    history[dealNumber - 1][0] = ns;
    history[dealNumber - 1][1] = ew;
  }
  char ct[24];
  contractText(ct, sizeof ct);
  const int need = 6 + deal.level, made = deal.declarerTricks();
  if (made >= need) {
    snprintf(message, sizeof message, "%s made%s: %+d for %s", ct, made > need ? " with overtricks" : "", lastScore,
             side == 0 ? "NS" : "EW");
  } else {
    snprintf(message, sizeof message, "%s down %d: %d for %s", ct, need - made, -lastScore, side == 0 ? "EW" : "NS");
  }
  phase = Phase::DealOver;
  refreshWhole();
}

void BridgeActivity::schedule() {
  if (phase != Phase::Playing || deal.isOver() || trickHeld) return;
  if (iControl()) {
    focusLegal();
    return;
  }
  botAt = millis() + BOT_MS;
}

void BridgeActivity::focusLegal() {
  if (dummyTurn()) {
    dummyCursor = 0;
    return;
  }
  const Set legal = deal.legal(0);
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
}

void BridgeActivity::tick() {
  if (overlay != Overlay::None) return;
  const unsigned long now = millis();
  if (phase == Phase::Bidding) {
    if (deal.bidding() && deal.turn != 0 && static_cast<long>(now - botAt) >= 0) {
      const int seat = deal.turn;
      makeCall(bridge::ai::chooseCall(deal, seat), seat);
    }
    return;
  }
  if (phase != Phase::Playing) return;
  if (trickHeld) {
    if (skipHold || static_cast<long>(now - holdUntil) >= 0) collect();
    return;
  }
  if (!iControl() && !deal.isOver() && static_cast<long>(now - botAt) >= 0) {
    commit(bridge::ai::choosePlay(deal, deal.turn));
  }
}

// ---- Drawing ----

void BridgeActivity::draw() {
  if (phase == Phase::Title) {
    drawTitle();
    return;
  }
  drawTable();
  switch (overlay) {
    case Overlay::Menu:
      drawMenuPanel("Paused", MENU_ITEMS, MENU_COUNT, menuRow);
      break;
    case Overlay::Auction:
      drawAuction(true);
      break;
    default:
      if (phase == Phase::DealOver) drawDealOver();
      if (phase == Phase::GameOver) drawGameOver();
      break;
  }
}

void BridgeActivity::drawTitle() {
  const Rect c = content();
  const int y0 = c.y + 20;
  cards::drawCard(renderer, Card{14, cards::Spades}, 126, y0, 84, 118);
  cards::drawCard(renderer, Card{13, cards::Hearts}, 198, y0 - 8, 84, 118);
  cards::drawCard(renderer, Card{12, cards::Diamonds}, 270, y0, 84, 118);
  int y = y0 + 130;
  textCentered(NOTOSANS_18_FONT_ID, Rect{0, y, W, 40}, "Bridge", true, true);
  y += 48;
  textCentered(UI_12_FONT_ID, Rect{0, y, W, fontH()}, "You + North vs West + East. Natural bidding:");
  y += fontH() + 2;
  textCentered(UI_12_FONT_ID, Rect{0, y, W, fontH()}, "1NT 15-17, five-card majors, weak twos, 2C strong.");
  y += fontH() + 20;
  char v[8];
  snprintf(v, sizeof v, "%d", DEAL_CHOICES[dealsIndex]);
  drawMenuRow(Rect{36, y, W - 72, 44}, "Start game", nullptr, titleRow == 0);
  drawMenuRow(Rect{36, y + 56, W - 72, 44}, "Deals", v, titleRow == 1);
  drawMenuRow(Rect{36, y + 112, W - 72, 44}, "Exit to home", nullptr, titleRow == 2);
  y += 180;
  textCentered(UI_10_FONT_ID, Rect{0, y, W, 20}, "Duplicate-style scoring each deal, vulnerability rotates.");
  textCentered(UI_10_FONT_ID, Rect{0, y + 22, W, 20}, "When you declare you play dummy's cards too (side keys, Select).");
  textCentered(UI_10_FONT_ID, Rect{0, y + 44, W, 20}, "When North declares you are dummy and the bot plays both.");
  char buf[48];
  const X3AppsStore& st = X3APPS;
  snprintf(buf, sizeof buf, "Record: %d wins, %d losses", st.wins[X3AppsStore::BRIDGE], st.losses[X3AppsStore::BRIDGE]);
  textCentered(UI_10_FONT_ID, Rect{0, y + 74, W, 20}, buf);
}

void BridgeActivity::drawTable() {
  char lines[4][28];
  const char* linePtrs[4];
  for (int s = 0; s < 4; ++s) {
    if (phase == Phase::Bidding) {
      char lb[8] = "-";
      for (int i = deal.auctionLen - 1; i >= 0; --i) {
        if (((deal.dealer + i) & 3) == s) {
          bridge::callLabel(deal.auction[i], lb, sizeof lb);
          break;
        }
      }
      snprintf(lines[s], sizeof lines[s], "%s%s", deal.dealer == s ? "dealer  " : "", lb);
    } else {
      snprintf(lines[s], sizeof lines[s], "%s%d trick%s",
               s == deal.declarer ? "declarer  " : (s == deal.dummy() ? "dummy  " : ""), deal.won[s],
               deal.won[s] == 1 ? "" : "s");
    }
    linePtrs[s] = lines[s];
  }
  const bool playingTurn = phase == Phase::Playing && !trickHeld && !deal.isOver();
  const bool biddingTurn = phase == Phase::Bidding && deal.bidding();
  int active = playingTurn || biddingTurn ? deal.turn : -1;
  if (playingTurn && active >= 0) active = deal.controller(active);
  const bool dummyNorth = phase == Phase::Playing && deal.dummy() == 2;
  if (!dummyNorth) {
    drawPlates(NAMES, linePtrs, active == 0 ? -1 : active);
  } else {
    // North's plate gives way to the dummy fan; West and East keep theirs.
    const int t = top();
    drawSeatPlate(6, t + 104, 112, NAMES[1], lines[1], active == 1);
    drawSeatPlate(W - 6 - 112, t + 104, 112, NAMES[3], lines[3], active == 3);
  }
  if (phase == Phase::Playing || phase == Phase::DealOver) drawDummy();
  if (phase == Phase::Bidding) {
    if (myBidTurn()) {
      drawBidPicker();
    } else {
      drawAuction(false);
    }
  } else if (trickHeld) {
    drawTrick(shownTrick, shownWinner);
  } else {
    drawTrick(deal.trick, -1);
  }
  drawMessage();
  drawYourPlate(lines[0], active == 0,
                phase == Phase::Bidding ? "your call" : (dummyTurn() ? "play dummy" : "your turn"));
  const bool showCursor =
      (phase == Phase::Playing && !dummyTurn() && !trickHeld) || (phase == Phase::Bidding && !myBidTurn());
  const bool iAmDummy = phase == Phase::Playing && deal.dummy() == 0;
  drawHand(showCursor && !iAmDummy, Set{}, myPlayTurn() && !dummyTurn(),
           myPlayTurn() && !dummyTurn() ? deal.legal(0) : Set{}, Set{}, false);
}

// Dummy's hand face up: North as a fan across the top, East or West as a column of small cards.
void BridgeActivity::drawDummy() {
  const int d = deal.dummy();
  if (d < 0 || d == 0) return;
  Card list[13];
  const int n = cards::sortedHand(deal.hands[d], byRank, list);
  if (n == 0) return;
  const bool mine = deal.declarer == 0;
  const bool onDummy = myPlayTurn() && dummyTurn();
  const Set legal = onDummy ? deal.legal(d) : Set{};
  if (d == 2) {
    const int cw = 44, ch = 60, t = top();
    const int span = W - 24 - cw;
    int step = n > 1 ? span / (n - 1) : 0;
    if (step > 30) step = 30;
    const int x0 = (W - (step * (n - 1) + cw)) / 2;
    for (int i = 0; i < n; ++i) {
      cards::Style st;
      st.inverted = onDummy && i == dummyCursor;
      st.dimmed = onDummy && !legal.contains(list[i]);
      st.pip = false;
      cards::drawCard(renderer, list[i], x0 + i * step, t + 4 + (st.inverted ? 0 : 8), cw, ch, st);
    }
    text(UI_10_FONT_ID, 8, t + 72, mine ? "Dummy (yours to play)" : "Dummy", true, true);
    return;
  }
  // East / West: a column down the side.
  const int cw = 40, ch = 54, t = top();
  const int x = d == 1 ? 6 : W - 6 - cw;
  const int y0 = t + 160;
  const int avail = handTop() - 10 - y0 - ch;
  int step = n > 1 ? avail / (n - 1) : 0;
  if (step > 22) step = 22;
  for (int i = 0; i < n; ++i) {
    cards::Style st;
    st.pip = false;
    st.inverted = onDummy && i == dummyCursor;
    st.dimmed = onDummy && !legal.contains(list[i]);
    cards::drawCard(renderer, list[i], x, y0 + i * step, cw, ch, st);
  }
}

void BridgeActivity::drawBidPicker() {
  const Rect in = centrePanel(300, 190, "Your call");
  char lb[8];
  bridge::callLabel(callAt(callIndex), lb, sizeof lb);
  textCentered(NOTOSANS_18_FONT_ID, Rect{in.x, in.y, in.width, 44}, lb, true, true);
  // Neighbouring calls for context.
  const int n = legalCallCount();
  char line[64] = "";
  for (int k = -2; k <= 2; ++k) {
    const int i = callIndex + k;
    if (i < 0 || i >= n) continue;
    char t[10];
    bridge::callLabel(callAt(i), t, sizeof t);
    char piece[16];
    snprintf(piece, sizeof piece, k == 0 ? "[%s] " : "%s ", t);
    strlcat(line, piece, sizeof line);
  }
  textCentered(UI_10_FONT_ID, Rect{in.x, in.y + 50, in.width, 20}, line);
  char buf[48];
  int by;
  const Call h = deal.highestBid(by);
  if (by >= 0) {
    char hb[8];
    bridge::callLabel(h, hb, sizeof hb);
    snprintf(buf, sizeof buf, "Highest so far: %s by %s", hb, cards::SEAT_SHORT[by]);
  } else {
    snprintf(buf, sizeof buf, "No bid yet");
  }
  textCentered(UI_10_FONT_ID, Rect{in.x, in.y + 76, in.width, 20}, buf);
  snprintf(buf, sizeof buf, "%d HCP in your hand", bridge::ai::hcp(deal.hands[0]));
  textCentered(UI_10_FONT_ID, Rect{in.x, in.y + 98, in.width, 20}, buf);
  textCentered(UI_10_FONT_ID, Rect{in.x, in.y + 122, in.width, 20}, "Side keys step, Left/Right a level, Select bids");
}

void BridgeActivity::drawAuction(const bool overlayPanel) {
  const int rows = (deal.auctionLen + deal.dealer + 3) / 4 + 1;
  const int rowH = fontH() + 2;
  Rect in;
  if (overlayPanel) {
    in = panel(400, 150 + rowH * (rows + 4), "Auction & scores");
  } else {
    in = centrePanel(300, 60 + rowH * (rows + 1 > 6 ? 6 : rows + 1), "Auction");
  }
  const int colW = in.width / 4;
  static const char* const HEAD[4] = {"W", "N", "E", "S"};
  int y = in.y;
  for (int k = 0; k < 4; ++k) textCentered(UI_12_FONT_ID, Rect{in.x + k * colW, y, colW, rowH}, HEAD[k], true, true);
  y += rowH;
  renderer.fillRect(in.x, y, in.width, 1, true);
  y += 3;
  // Lay out from West (column 0). Seat s maps to column (s + 3) % 4... W=1->0, N=2->1, E=3->2, S=0->3.
  int col = (deal.dealer + 3) % 4;
  int x = in.x + col * colW;
  const int maxRows = overlayPanel ? rows : 6;
  int rowCount = 0;
  for (int i = 0; i < deal.auctionLen && rowCount < maxRows; ++i) {
    char lb[8];
    bridge::callLabel(deal.auction[i], lb, sizeof lb);
    textCentered(UI_12_FONT_ID, Rect{x, y, colW, rowH}, lb, true, !deal.auction[i].isPass());
    ++col;
    x += colW;
    if (col == 4) {
      col = 0;
      x = in.x;
      y += rowH;
      ++rowCount;
    }
  }
  if (!overlayPanel) return;
  y += rowH + 8;
  renderer.fillRect(in.x, y, in.width, 2, true);
  y += 8;
  char buf[48];
  char ct[24];
  contractText(ct, sizeof ct);
  snprintf(buf, sizeof buf, "Contract: %s", ct);
  text(UI_12_FONT_ID, in.x, y, buf, true, true);
  y += rowH + 4;
  snprintf(buf, sizeof buf, "Totals: NS %d, EW %d  |  deal %d of %d", totals[0], totals[1], dealNumber, dealsSetting);
  text(UI_10_FONT_ID, in.x, y, buf);
}

void BridgeActivity::drawDealOver() {
  const Rect in = panel(420, 170, dealNumber >= dealsSetting ? "Last deal" : "Deal over");
  char ct[24], buf[64];
  contractText(ct, sizeof ct);
  if (deal.passedOut) {
    snprintf(buf, sizeof buf, "Passed out");
  } else {
    snprintf(buf, sizeof buf, "%s: %d tricks, %+d", ct, deal.declarerTricks(), lastScore);
  }
  textCentered(UI_12_FONT_ID, Rect{in.x, in.y + 8, in.width, fontH()}, buf, true, true);
  snprintf(buf, sizeof buf, "NS %d  |  EW %d", totals[0], totals[1]);
  textCentered(UI_12_FONT_ID, Rect{in.x, in.y + 12 + fontH(), in.width, fontH()}, buf);
  textCentered(UI_10_FONT_ID, Rect{in.x, in.y + 90, in.width, 20},
               dealNumber >= dealsSetting ? "Select: see results" : "Select: next deal");
}

void BridgeActivity::drawGameOver() {
  const bool win = totals[0] > totals[1];
  static bool recorded = false;
  if (!recorded) {
    X3AppsStore& st = X3APPS;
    if (totals[0] != totals[1]) ++(win ? st.wins : st.losses)[X3AppsStore::BRIDGE];
    st.saveToFile();
    recorded = true;
  }
  const Rect in = panel(380, 170, totals[0] == totals[1] ? "A tie" : (win ? "You win!" : "They win"));
  char buf[48];
  snprintf(buf, sizeof buf, "NS %d  |  EW %d", totals[0], totals[1]);
  textCentered(UI_12_FONT_ID, Rect{in.x, in.y + 10, in.width, fontH()}, buf, true, true);
  snprintf(buf, sizeof buf, "%d deals", dealsSetting);
  textCentered(UI_12_FONT_ID, Rect{in.x, in.y + 14 + fontH(), in.width, fontH()}, buf);
  textCentered(UI_10_FONT_ID, Rect{in.x, in.y + 80, in.width, 20}, "Select: new game  |  Back: menu");
}
