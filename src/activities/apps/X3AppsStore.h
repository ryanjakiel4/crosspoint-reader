#pragma once
#include <ArduinoJson.h>
#include <PersistableStore.h>

#include <cstdint>

// Saved state for the X3 app ports: bests and the Sudoku in progress. One JSON file on the SD card.
class X3AppsStore : public PersistableStore<X3AppsStore> {
  X3AppsStore() = default;
  ~X3AppsStore() = default;
  friend class PersistableStore<X3AppsStore>;

 public:
  static const char* getFilePath() { return "/.crosspoint/x3apps.json"; }
  void toJson(JsonDocument& doc) const;
  bool fromJson(JsonVariantConst doc);

  uint32_t best2048 = 0;
  uint16_t minesBest[3] = {0, 0, 0};  // seconds per difficulty, 0 = none
  uint16_t fourRowWins = 0, fourRowLosses = 0;
  // Sudoku in progress: 81 cells each for the puzzle, the solution, the player's entries (0 = empty)
  // and a 9-bit pencil mask; sudokuSaved is false when nothing is stored.
  bool sudokuSaved = false;
  uint8_t sudokuDifficulty = 0;
  uint8_t sudokuPuzzle[81] = {};
  uint8_t sudokuSolution[81] = {};
  uint8_t sudokuCells[81] = {};
  uint16_t sudokuPencil[81] = {};
};

#define X3APPS X3AppsStore::getInstance()
