#pragma once
#include <cstdint>

#include "Cards.h"
#include "X3AppActivity.h"
#include "fontIds.h"

// Shared table for the four-seat trick-taking games (Hearts, Spades, Wizard): seat plates around
// the trick area, the player's fanned hand along the bottom with an inverted cursor card, a
// status line, and the paused/scores panels. Seats: 0 you (South), 1 West, 2 North, 3 East.
class TrickTableActivity : public X3AppActivity {
 public:
  TrickTableActivity(const char* name, GfxRenderer& renderer, MappedInputManager& mappedInput)
      : X3AppActivity(name, renderer, mappedInput) {}

 protected:
  static constexpr int W = 480;
  static constexpr int HAND_W = 66, HAND_H = 100, HAND_RAISE = 24;
  static constexpr int TRICK_W = 70, TRICK_H = 98;
  static constexpr int PLATE_H = 50;

  // The player's hand as shown (sorted), the cursor on it, and the status line.
  cards::Card shown[16];
  int shownCount = 0;
  int cursor = 0;
  bool byRank = false;
  char message[72] = "";

  // Timers (millis): a finished trick stays on the table until holdUntil, bots act at botAt.
  unsigned long holdUntil = 0, botAt = 0;
  bool trickHeld = false;
  bool skipHold = false;

  int top() const { return content().y; }
  Rect handRect() const { return Rect{0, handTop() - 6, W, content().y + content().height - handTop() + 6}; }
  Rect tableRect() const { return Rect{0, top(), W, handTop() - 6 - top()}; }
  int handTop() const { return content().y + content().height - 4 - HAND_H - HAND_RAISE; }
  int plateY() const { return top() + 376; }
  int messageY() const { return top() + 340; }
  // Centre of each seat's played card: South, West, North, East.
  void trickCentre(int seat, int& cx, int& cy) const;

  cards::Card cursorCard() const {
    return shownCount ? shown[cursor < shownCount ? cursor : shownCount - 1] : cards::Card{};
  }
  void clampCursor() {
    if (cursor >= shownCount) cursor = shownCount ? shownCount - 1 : 0;
    if (cursor < 0) cursor = 0;
  }
  void moveCursor(int step);
  // Re-sort the hand, keeping the cursor on the same card where possible.
  void setHand(cards::Set hand);
  int indexOf(cards::Card c) const;

  // Any card: normal faces, or the Wizard / Jester label cards (suit 4).
  void drawAnyCard(cards::Card c, int x, int y, int w, int h, const cards::Style& st) const;
  void drawSeatPlate(int x, int y, int w, const char* name, const char* line, bool active) const;
  // The three opponent plates; lines[] are per seat.
  void drawPlates(const char* const names[4], const char* const lines[4], int activeSeat) const;
  void drawTrick(const cards::Trick& t, int winnerSeat) const;
  void drawMessage() const;
  void drawYourPlate(const char* line, bool active, const char* activeText) const;
  // Fan: cursor card inverted, picked cards raised, cards outside `playable` dimmed (when
  // usePlayable), `marked` cards get a thick border.
  void drawHand(bool showCursor, cards::Set picked, bool usePlayable, cards::Set playable, cards::Set marked,
                bool faceDown) const;
  void drawMenuPanel(const char* heading, const char* const* items, int count, int selected) const;
  // Simple panel centred in the trick area (passing, bidding).
  Rect centrePanel(int width, int height, const char* heading) const;
};
