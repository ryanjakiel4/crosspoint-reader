#pragma once
#include <cstdint>
#include <memory>

#include "X3AppActivity.h"

// Mines: rockers move the cursor, S1 reveals (or chords a satisfied number), S2 flags, hold S1 for
// the menu. The X3 Sim's no-guess board solver is not ported: its enumeration is too slow for the
// ESP32-C3, so boards here are plain random with a safe first click.
class MinesActivity final : public X3AppActivity {
 public:
  MinesActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : X3AppActivity("Mines", renderer, mappedInput) {}
  void onEnter() override;
  void onExit() override;

 private:
  enum class Phase : uint8_t { Playing, Menu };
  enum class Status : uint8_t { Ready, Playing, Won, Lost };
  enum Cell : uint8_t { HIDDEN = 0, FLAGGED = 1, REVEALED = 2 };
  static constexpr int MENU_COUNT = 4;
  static constexpr int MAX_CELLS = 16 * 22;

  int difficulty = 0;
  int cols = 9, rows = 9, mineCount = 10;
  // Board storage: one byte per cell (state in bits 0-1, mine in bit 2, adjacent count in bits 4-7).
  std::unique_ptr<uint8_t[]> cell;
  Status status = Status::Ready;
  Phase phase = Phase::Playing;
  int cursor = 0;
  int menuRow = 0;
  int revealed = 0;
  int exploded = -1;
  unsigned long startMs = 0, elapsedMs = 0;
  char message[40] = "";

  void handleInput() override;
  void draw() override;
  SoftKeys softKeys() const override;
  const char* title() const override { return "Mines"; }
  const char* subtitle() const override;
  bool preventAutoSleep() override { return status == Status::Playing; }

  int count() const { return cols * rows; }
  uint8_t state(int i) const { return cell[i] & 3; }
  bool isMine(int i) const { return cell[i] & 4; }
  int number(int i) const { return cell[i] >> 4; }
  void setState(int i, uint8_t s) { cell[i] = (cell[i] & ~3) | s; }
  int neighbours(int i, int* out) const;
  void newGame();
  void placeMines(int safe);
  void reveal(int i);
  void open(int start);
  void chord(int i);
  bool canChord(int i) const;
  void finishMove(bool hitMine);
  int cellSize() const;
  Rect boardRect() const;
  Rect cellRect(int i) const;
  mutable char subtitleBuf[40] = {};
};
