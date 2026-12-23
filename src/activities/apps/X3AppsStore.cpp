#include "X3AppsStore.h"

#include <cstring>

namespace {
// 81 digits as a string of '0'..'9'; pencil masks as hex nibbles are too long, so they use base-32
// characters '0'..'9','A'..'V' per 5 bits (two characters per cell).
void digitsToJson(JsonDocument& doc, const char* key, const uint8_t* cells) {
  char buf[82];
  for (int i = 0; i < 81; ++i) buf[i] = '0' + (cells[i] % 10);
  buf[81] = 0;
  doc[key] = buf;
}

void digitsFromJson(JsonVariantConst doc, const char* key, uint8_t* cells) {
  const char* s = doc[key] | "";
  for (int i = 0; i < 81; ++i) cells[i] = s[i] >= '0' && s[i] <= '9' ? s[i] - '0' : 0;
}

char b32(int v) { return v < 10 ? '0' + v : 'A' + v - 10; }
int fromB32(char c) { return c >= 'A' ? c - 'A' + 10 : c - '0'; }
}  // namespace

void X3AppsStore::toJson(JsonDocument& doc) const {
  doc["best2048"] = best2048;
  JsonArray mb = doc["minesBest"].to<JsonArray>();
  for (int i = 0; i < 3; ++i) mb.add(minesBest[i]);
  doc["fourRowWins"] = fourRowWins;
  doc["fourRowLosses"] = fourRowLosses;
  doc["sudokuSaved"] = sudokuSaved;
  if (sudokuSaved) {
    doc["sudokuDifficulty"] = sudokuDifficulty;
    digitsToJson(doc, "sudokuPuzzle", sudokuPuzzle);
    digitsToJson(doc, "sudokuSolution", sudokuSolution);
    digitsToJson(doc, "sudokuCells", sudokuCells);
    char buf[163];
    for (int i = 0; i < 81; ++i) {
      buf[2 * i] = b32((sudokuPencil[i] >> 5) & 31);
      buf[2 * i + 1] = b32(sudokuPencil[i] & 31);
    }
    buf[162] = 0;
    doc["sudokuPencil"] = buf;
  }
}

bool X3AppsStore::fromJson(JsonVariantConst doc) {
  best2048 = doc["best2048"] | 0u;
  JsonArrayConst mb = doc["minesBest"].as<JsonArrayConst>();
  int i = 0;
  for (JsonVariantConst v : mb) {
    if (i < 3) minesBest[i++] = v.as<uint16_t>();
  }
  fourRowWins = doc["fourRowWins"] | 0;
  fourRowLosses = doc["fourRowLosses"] | 0;
  sudokuSaved = doc["sudokuSaved"] | false;
  if (sudokuSaved) {
    sudokuDifficulty = doc["sudokuDifficulty"] | 0;
    digitsFromJson(doc, "sudokuPuzzle", sudokuPuzzle);
    digitsFromJson(doc, "sudokuSolution", sudokuSolution);
    digitsFromJson(doc, "sudokuCells", sudokuCells);
    const char* p = doc["sudokuPencil"] | "";
    const bool ok = strlen(p) == 162;
    for (int c = 0; c < 81; ++c) sudokuPencil[c] = ok ? (fromB32(p[2 * c]) << 5) | fromB32(p[2 * c + 1]) : 0;
  }
  return true;
}
