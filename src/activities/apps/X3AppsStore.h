#pragma once
#include <ArduinoJson.h>
#include <PersistableStore.h>

#include <cstdint>
#include <string>

// Saved state for the X3 app ports: bests and the Sudoku in progress. One JSON file on the SD card.
class X3AppsStore : public PersistableStore<X3AppsStore> {
  X3AppsStore() = default;
  ~X3AppsStore() = default;
  friend class PersistableStore<X3AppsStore>;

 public:
  static const char* getFilePath() { return "/.crosspoint/x3apps.json"; }
  void toJson(JsonDocument& doc) const;
  bool fromJson(JsonVariantConst doc);
  // Reads /x3keys.txt from the card root (lines "esv=..." and "youversion=..."), stores any keys it
  // finds, saves, and deletes the file. Returns how many keys were taken. Lets a long key be typed
  // on a computer and dropped on the card instead of entered with the on-screen keyboard.
  int importKeysFile();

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
  // Solitaire settings and the games in progress (serialized by the engines; empty = none).
  uint8_t klondikeDraw = 1;
  bool klondikeWinning = true;
  std::string klondikeSave;
  uint8_t spiderSuits = 1;
  bool spiderWinning = true;
  std::string spiderSave;
  std::string freecellSave;
  uint16_t klondikeWins = 0, spiderWins = 0;

  // Scripture apps.
  std::string esvKey, yvpKey;
  uint8_t bibleSource = 0;  // scripture::Source: 0 ESV, 1 NIV, 2 BSB
  uint8_t textSize = 1;     // 0 small, 1 medium, 2 large
  uint8_t bibleBook = 42, bibleChapter = 1;
  uint8_t recentBook[8] = {}, recentChapter[8] = {}, recentCount = 0;
  uint8_t trackBook[4] = {0, 39, 18, 19}, trackChapter[4] = {1, 1, 1, 1};
  uint32_t trackDone[4] = {0, 0, 0, 0};  // yyyymmdd the track was last read
  uint64_t verseFavs = 0;
  uint32_t votdDate = 0;     // yyyymmdd of the sleep screen last written
  bool votdAuto = false;     // refresh the verse sleep screen daily at sleep
  std::string triviaSeen;    // hex bitmap over the bank
  std::string triviaMissed;  // comma-separated question indices
  uint16_t triviaRight[6] = {}, triviaAttempts[6] = {};
  uint8_t triviaDifficulty = 0;
  uint16_t triviaBest = 0;

  // Game records: wins / losses by GameId.
  enum GameId : uint8_t {
    CHESS,
    CHECKERS,
    FREECELL,
    BRIDGE,
    HEARTS,
    SPADES,
    WIZARD,
    FOURROW,
    ROUTE,
    OUTBID,
    ENCLOSURE,
    ODDS,
    MINES,
    SUDOKU,
    MEMORIZE,
    GAME_COUNT
  };
  uint16_t wins[GAME_COUNT] = {}, losses[GAME_COUNT] = {};

  // Kids and words.
  uint8_t letterMisses[26] = {};
  uint16_t memoryBestTurns = 0;
  uint8_t mathBest[12] = {};
  uint16_t learnStickers = 0;
  uint8_t wordBox[46] = {};
  uint16_t wordDue[46] = {};  // day number (epoch days); 0 = never seen

  // Weather and photo frame.
  std::string weatherZip, weatherName;
  float weatherLat = 0, weatherLon = 0;
  uint8_t weatherUnits = 0;  // 0 F/mph, 1 C/kmh
  uint16_t frameInterval = 3600;
  uint8_t frameOrder = 0, frameFit = 0;
  std::string framePhoto;
};

#define X3APPS X3AppsStore::getInstance()
