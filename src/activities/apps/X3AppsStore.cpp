#include "X3AppsStore.h"

#include <HalStorage.h>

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
  doc["klondikeDraw"] = klondikeDraw;
  doc["klondikeWinning"] = klondikeWinning;
  doc["klondikeSave"] = klondikeSave;
  doc["klondikeWins"] = klondikeWins;
  doc["spiderSuits"] = spiderSuits;
  doc["spiderWinning"] = spiderWinning;
  doc["spiderSave"] = spiderSave;
  doc["freecellSave"] = freecellSave;
  doc["spiderWins"] = spiderWins;
  doc["esvKey"] = esvKey;
  doc["yvpKey"] = yvpKey;
  doc["bibleSource"] = bibleSource;
  doc["textSize"] = textSize;
  doc["bibleBook"] = bibleBook;
  doc["bibleChapter"] = bibleChapter;
  JsonArray rb = doc["recents"].to<JsonArray>();
  for (int i = 0; i < recentCount; ++i) {
    rb.add(recentBook[i]);
    rb.add(recentChapter[i]);
  }
  JsonArray tr = doc["tracks"].to<JsonArray>();
  for (int i = 0; i < 4; ++i) {
    tr.add(trackBook[i]);
    tr.add(trackChapter[i]);
    tr.add(trackDone[i]);
  }
  doc["verseFavs"] = verseFavs;
  doc["votdDate"] = votdDate;
  doc["votdAuto"] = votdAuto;
  doc["triviaSeen"] = triviaSeen;
  doc["triviaMissed"] = triviaMissed;
  JsonArray tq = doc["triviaStats"].to<JsonArray>();
  for (int i = 0; i < 6; ++i) {
    tq.add(triviaRight[i]);
    tq.add(triviaAttempts[i]);
  }
  doc["triviaDifficulty"] = triviaDifficulty;
  doc["triviaBest"] = triviaBest;
  JsonArray wl = doc["winsLosses"].to<JsonArray>();
  for (int i = 0; i < GAME_COUNT; ++i) {
    wl.add(wins[i]);
    wl.add(losses[i]);
  }
  JsonArray lm = doc["letterMisses"].to<JsonArray>();
  for (int i = 0; i < 26; ++i) lm.add(letterMisses[i]);
  doc["memoryBestTurns"] = memoryBestTurns;
  JsonArray mbst = doc["mathBest"].to<JsonArray>();
  for (int i = 0; i < 12; ++i) mbst.add(mathBest[i]);
  doc["learnStickers"] = learnStickers;
  JsonArray wb = doc["words"].to<JsonArray>();
  for (int i = 0; i < 46; ++i) {
    wb.add(wordBox[i]);
    wb.add(wordDue[i]);
  }
  doc["weatherZip"] = weatherZip;
  doc["weatherName"] = weatherName;
  doc["weatherLat"] = weatherLat;
  doc["weatherLon"] = weatherLon;
  doc["weatherUnits"] = weatherUnits;
  doc["frameInterval"] = frameInterval;
  doc["frameOrder"] = frameOrder;
  doc["frameFit"] = frameFit;
  doc["framePhoto"] = framePhoto;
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
  klondikeDraw = doc["klondikeDraw"] | 1;
  klondikeWinning = doc["klondikeWinning"] | true;
  klondikeSave = doc["klondikeSave"] | "";
  klondikeWins = doc["klondikeWins"] | 0;
  spiderSuits = doc["spiderSuits"] | 1;
  spiderWinning = doc["spiderWinning"] | true;
  spiderSave = doc["spiderSave"] | "";
  freecellSave = doc["freecellSave"] | "";
  spiderWins = doc["spiderWins"] | 0;
  esvKey = doc["esvKey"] | "";
  yvpKey = doc["yvpKey"] | "";
  bibleSource = doc["bibleSource"] | 0;
  textSize = doc["textSize"] | 1;
  bibleBook = doc["bibleBook"] | 42;
  bibleChapter = doc["bibleChapter"] | 1;
  recentCount = 0;
  {
    JsonArrayConst a = doc["recents"].as<JsonArrayConst>();
    int k = 0;
    uint8_t pending = 0;
    for (JsonVariantConst v : a) {
      if (k % 2 == 0) {
        pending = v.as<uint8_t>();
      } else if (recentCount < 8) {
        recentBook[recentCount] = pending;
        recentChapter[recentCount] = v.as<uint8_t>();
        ++recentCount;
      }
      ++k;
    }
  }
  {
    JsonArrayConst a = doc["tracks"].as<JsonArrayConst>();
    int k = 0;
    for (JsonVariantConst v : a) {
      const int t = k / 3;
      if (t < 4) {
        if (k % 3 == 0) trackBook[t] = v.as<uint8_t>();
        if (k % 3 == 1) trackChapter[t] = v.as<uint8_t>();
        if (k % 3 == 2) trackDone[t] = v.as<uint32_t>();
      }
      ++k;
    }
  }
  verseFavs = doc["verseFavs"] | 0ULL;
  votdDate = doc["votdDate"] | 0u;
  votdAuto = doc["votdAuto"] | false;
  triviaSeen = doc["triviaSeen"] | "";
  triviaMissed = doc["triviaMissed"] | "";
  {
    JsonArrayConst a = doc["triviaStats"].as<JsonArrayConst>();
    int k = 0;
    for (JsonVariantConst v : a) {
      if (k / 2 < 6) {
        if (k % 2 == 0) triviaRight[k / 2] = v.as<uint16_t>();
        if (k % 2 == 1) triviaAttempts[k / 2] = v.as<uint16_t>();
      }
      ++k;
    }
  }
  triviaDifficulty = doc["triviaDifficulty"] | 0;
  triviaBest = doc["triviaBest"] | 0;
  {
    JsonArrayConst a = doc["winsLosses"].as<JsonArrayConst>();
    int k = 0;
    for (JsonVariantConst v : a) {
      if (k / 2 < GAME_COUNT) {
        if (k % 2 == 0) wins[k / 2] = v.as<uint16_t>();
        if (k % 2 == 1) losses[k / 2] = v.as<uint16_t>();
      }
      ++k;
    }
  }
  {
    JsonArrayConst a = doc["letterMisses"].as<JsonArrayConst>();
    int k = 0;
    for (JsonVariantConst v : a) {
      if (k < 26) letterMisses[k] = v.as<uint8_t>();
      ++k;
    }
  }
  memoryBestTurns = doc["memoryBestTurns"] | 0;
  {
    JsonArrayConst a = doc["mathBest"].as<JsonArrayConst>();
    int k = 0;
    for (JsonVariantConst v : a) {
      if (k < 12) mathBest[k] = v.as<uint8_t>();
      ++k;
    }
  }
  learnStickers = doc["learnStickers"] | 0;
  {
    JsonArrayConst a = doc["words"].as<JsonArrayConst>();
    int k = 0;
    for (JsonVariantConst v : a) {
      if (k / 2 < 46) {
        if (k % 2 == 0) wordBox[k / 2] = v.as<uint8_t>();
        if (k % 2 == 1) wordDue[k / 2] = v.as<uint16_t>();
      }
      ++k;
    }
  }
  weatherZip = doc["weatherZip"] | "";
  weatherName = doc["weatherName"] | "";
  weatherLat = doc["weatherLat"] | 0.0f;
  weatherLon = doc["weatherLon"] | 0.0f;
  weatherUnits = doc["weatherUnits"] | 0;
  frameInterval = doc["frameInterval"] | 3600;
  frameOrder = doc["frameOrder"] | 0;
  frameFit = doc["frameFit"] | 0;
  framePhoto = doc["framePhoto"] | "";
  return true;
}

static void trimInPlace(std::string& s) {
  size_t b = 0, e = s.size();
  while (b < e && (s[b] == ' ' || s[b] == '\t' || s[b] == '\r' || s[b] == '"' || s[b] == '\'')) ++b;
  while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t' || s[e - 1] == '\r' || s[e - 1] == '"' || s[e - 1] == '\'')) --e;
  s.assign(s, b, e - b);
}

int X3AppsStore::importKeysFile() {
  constexpr const char* PATH = "/x3keys.txt";
  if (!Storage.exists(PATH)) return 0;
  HalFile f;
  if (!Storage.openFileForRead("X3K", PATH, f)) return 0;
  std::string body;
  char buf[128];
  while (body.size() < 4096) {
    const int n = f.read(reinterpret_cast<uint8_t*>(buf), sizeof buf);
    if (n <= 0) break;
    body.append(buf, n);
  }
  f.close();

  int taken = 0;
  size_t pos = 0;
  while (pos < body.size()) {
    size_t nl = body.find('\n', pos);
    if (nl == std::string::npos) nl = body.size();
    std::string line = body.substr(pos, nl - pos);
    pos = nl + 1;
    size_t sep = line.find_first_of("=:");
    if (sep == std::string::npos) continue;
    std::string name = line.substr(0, sep), value = line.substr(sep + 1);
    trimInPlace(name);
    trimInPlace(value);
    for (auto& ch : name) ch = static_cast<char>(tolower(static_cast<unsigned char>(ch)));
    if (value.empty() || value.size() > 200) continue;
    if (name == "esv" || name == "esv_key" || name == "esvkey") {
      esvKey = value;
      ++taken;
    } else if (name == "youversion" || name == "yvp" || name == "yvpkey" || name == "youversion_key") {
      yvpKey = value;
      ++taken;
    } else if (name == "translation" || name == "bible") {
      for (auto& ch : value) ch = static_cast<char>(tolower(static_cast<unsigned char>(ch)));
      if (value == "esv") bibleSource = 0;
      if (value == "niv") bibleSource = 1;
      if (value == "bsb") bibleSource = 2;
      ++taken;
    }
  }
  if (taken > 0) saveToFile();
  Storage.remove(PATH);
  return taken;
}
