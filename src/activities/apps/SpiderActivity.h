#pragma once
#include <memory>

#include "SpiderGame.h"
#include "X3AppActivity.h"

// Spider (1, 2 or 4 suits). Left rocker steps through the runs that can move (plus the stock),
// S1 picks a run up and puts it down (hold S1: undo), B3 shows a hint, B4 deals a row, S2 cancels
// a pick-up or opens the menu. "Winning deals only" (default on) draws from solved deal numbers.
class SpiderActivity final : public X3AppActivity {
 public:
  SpiderActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : X3AppActivity("Spider", renderer, mappedInput) {}
  void onEnter() override;
  void onExit() override;

 private:
  enum class Phase : uint8_t { Setup, Playing, Menu, Stuck, Over };
  struct Spot {
    bool stock = true;
    uint8_t col = 0, index = 0;
    bool operator==(const Spot& o) const { return stock == o.stock && (stock || (col == o.col && index == o.index)); }
    int order() const { return stock ? 0 : 10 + col * 200 + index; }
  };

  Phase phase = Phase::Setup;
  std::unique_ptr<spider::Session> session;
  Spot cursor;
  bool picking = false;
  Spot source;
  int targetIndex = 0;
  bool hasHint = false;
  spider::Move hintMove;
  int suitSetting = 1;
  bool winningOnly = true;
  int setupRow = 2, menuRow = 0;
  char message[48] = "";
  mutable char subtitleBuf[48] = {};

  void handleInput() override;
  void draw() override;
  SoftKeys softKeys() const override;
  const char* title() const override { return "Spider"; }
  const char* subtitle() const override;

  const spider::Game& game() const { return session->game; }
  bool inProgress() const { return session && session->movesMade > 0 && !game().isWon(); }
  int stops(Spot* out, int cap) const;
  int targets(uint8_t* out) const;
  bool currentTarget(int& out) const;
  int menuCount() const { return phase == Phase::Stuck ? 4 : 6; }
  const char* menuItem(int i) const;

  void pressSetup();
  void pressMenu();
  void pressPlaying();
  void pickOrPlace();
  void dealRow();
  void showHint();
  void undo();
  void newGame();
  void commit(const spider::Move& m);
  void afterChange();
  void settleCursor();
  void clearPick();
  void finishGame();
  void save();
  static const char* suitLabel(int n);

  // Layout: ten 48 px columns, 4 px gaps.
  int cardW() const { return 44; }
  int cardH() const { return 62; }
  int colX(const int c) const { return 6 + c * 47; }
  int topY() const { return content().y + 6; }
  int tabY() const { return content().y + 64; }
  int statusY() const { return content().y + content().height - 28; }
  int tabBottom() const { return statusY() - 4; }
  void steps(int hidden, int count, int& down, int& up) const;
  int cardY(int i, int hidden, int count) const;

  void drawSetup();
  void drawTable();
  void drawMenuOverlay();
  void drawOver();
};
