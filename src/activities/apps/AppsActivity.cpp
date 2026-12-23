#include "AppsActivity.h"

#include "BibleActivity.h"
#include "BridgeActivity.h"
#include "CheckersActivity.h"
#include "ChessActivity.h"
#include "EnclosureActivity.h"
#include "FourRowActivity.h"
#include "FreeCellActivity.h"
#include "Game2048Activity.h"
#include "HeartsActivity.h"
#include "KlondikeActivity.h"
#include "LearnActivity.h"
#include "LettersActivity.h"
#include "MathActivity.h"
#include "MemorizeActivity.h"
#include "MemoryActivity.h"
#include "MinesActivity.h"
#include "OddsActivity.h"
#include "OutbidActivity.h"
#include "PhotoFrameActivity.h"
#include "ReadingActivity.h"
#include "RouteActivity.h"
#include "SpadesActivity.h"
#include "SpiderActivity.h"
#include "StatsActivity.h"
#include "SudokuActivity.h"
#include "TriviaActivity.h"
#include "VerseActivity.h"
#include "WeatherActivity.h"
#include "WizardActivity.h"
#include "WordsActivity.h"
#include "X3AppsStore.h"
#include "activities/ActivityManager.h"

namespace fui = freeink::ui;

namespace {
struct AppEntry {
  const char* name;
  const char* blurb;
};
constexpr AppEntry APPS[] = {
    {"Daily reading", "Four tracks, a chapter a day, offline"},
    {"Bible", "Read any chapter (ESV or BSB)"},
    {"Verse of the day", "Daily verse, YouVersion art, sleep screen"},
    {"Bible Trivia", "758 questions in six sections"},
    {"Memorize", "Rebuild a verse word by word"},
    {"Chess", "Easy, Medium or Hard engine"},
    {"Checkers", "American rules, forced jumps"},
    {"Bridge", "Partnership bridge with natural bidding"},
    {"Hearts", "Avoid hearts and the queen; shoot the moon"},
    {"Spades", "Partnership Spades with Nil and Blind Nil"},
    {"Wizard", "Bid exactly: Wizards win, Jesters lose"},
    {"Klondike", "Classic solitaire, draw 1 or 3, winnable deals"},
    {"Spider", "1, 2 or 4 suits, winnable deals, hints and undo"},
    {"FreeCell", "Numbered deals, every one winnable"},
    {"Memory", "Find the pairs of playing cards"},
    {"Sudoku", "Generated 9x9 puzzles with pencil marks"},
    {"Mines", "Clear the field without hitting a mine"},
    {"Four Row", "Drop discs, line up four, beat the AI"},
    {"2048", "Slide and merge tiles to reach 2048"},
    {"Shortest Route", "Claim dots: shortest S-to-E route wins"},
    {"Outbid", "Secret bids, same units: a bluffing game"},
    {"Enclosure", "Draw lines, close shapes, claim the area"},
    {"The Odds", "Estimate a chance, then watch 200 runs"},
    {"Weather", "US ZIP forecast from Open-Meteo"},
    {"Photo frame", "Photos from /Photos on a timer"},
    {"Letters", "Alphabet, sounds, quiz and memory match"},
    {"Learn", "Counting, shapes and story order"},
    {"Math", "Sums, tables and number bonds for kids"},
    {"Words", "Vocabulary flash cards, spaced repetition"},
    {"Stats", "Wins, bests and progress across the apps"},
    {"Reset saved games", "Clears bests and the saved games"},
};
static_assert(sizeof(APPS) / sizeof(APPS[0]) == 31, "AppsActivity::APP_COUNT must match");
}  // namespace

AppsActivity::AppsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("Apps", renderer, mappedInput) {}

void AppsActivity::onEnter() {
  UiListActivity::onEnter();
  X3APPS.loadFromFile();
  X3APPS.importKeysFile();
  for (int i = 0; i < APP_COUNT; ++i) {
    fui::ListItem item;
    item.label = APPS[i].name;
    item.value = APPS[i].blurb;
    item.actionValue = static_cast<int16_t>(i);
    rows[i] = item;
  }
}

void AppsActivity::buildScreen(UiScreen& screen) {
  screen.setContentMarginFromScreen(safeAreaContentMargin(renderer));
  fui::ListProps props = makeListProps();
  props.items = rows;
  props.count = static_cast<uint16_t>(APP_COUNT);
  props.action = ACTION_ROW;
  props.labelText = screen.theme().smallText;
  props.labelText.maxLines = 2;
  syncListViewport(screen, props);
  screen.list(props);
}

void AppsActivity::activateIndex(const int index) {
  app.clearTapFlash();
  nav.selected = index;
  std::unique_ptr<Activity> next;
  switch (index) {
    case 0:
      next = std::make_unique<ReadingActivity>(renderer, mappedInput);
      break;
    case 1:
      next = std::make_unique<BibleActivity>(renderer, mappedInput);
      break;
    case 2:
      next = std::make_unique<VerseActivity>(renderer, mappedInput);
      break;
    case 3:
      next = std::make_unique<TriviaActivity>(renderer, mappedInput);
      break;
    case 4:
      next = std::make_unique<MemorizeActivity>(renderer, mappedInput);
      break;
    case 5:
      next = std::make_unique<ChessActivity>(renderer, mappedInput);
      break;
    case 6:
      next = std::make_unique<CheckersActivity>(renderer, mappedInput);
      break;
    case 7:
      next = std::make_unique<BridgeActivity>(renderer, mappedInput);
      break;
    case 8:
      next = std::make_unique<HeartsActivity>(renderer, mappedInput);
      break;
    case 9:
      next = std::make_unique<SpadesActivity>(renderer, mappedInput);
      break;
    case 10:
      next = std::make_unique<WizardActivity>(renderer, mappedInput);
      break;
    case 11:
      next = std::make_unique<KlondikeActivity>(renderer, mappedInput);
      break;
    case 12:
      next = std::make_unique<SpiderActivity>(renderer, mappedInput);
      break;
    case 13:
      next = std::make_unique<FreeCellActivity>(renderer, mappedInput);
      break;
    case 14:
      next = std::make_unique<MemoryActivity>(renderer, mappedInput);
      break;
    case 15:
      next = std::make_unique<SudokuActivity>(renderer, mappedInput);
      break;
    case 16:
      next = std::make_unique<MinesActivity>(renderer, mappedInput);
      break;
    case 17:
      next = std::make_unique<FourRowActivity>(renderer, mappedInput);
      break;
    case 18:
      next = std::make_unique<Game2048Activity>(renderer, mappedInput);
      break;
    case 19:
      next = std::make_unique<RouteActivity>(renderer, mappedInput);
      break;
    case 20:
      next = std::make_unique<OutbidActivity>(renderer, mappedInput);
      break;
    case 21:
      next = std::make_unique<EnclosureActivity>(renderer, mappedInput);
      break;
    case 22:
      next = std::make_unique<OddsActivity>(renderer, mappedInput);
      break;
    case 23:
      next = std::make_unique<WeatherActivity>(renderer, mappedInput);
      break;
    case 24:
      next = std::make_unique<PhotoFrameActivity>(renderer, mappedInput);
      break;
    case 25:
      next = std::make_unique<LettersActivity>(renderer, mappedInput);
      break;
    case 26:
      next = std::make_unique<LearnActivity>(renderer, mappedInput);
      break;
    case 27:
      next = std::make_unique<MathActivity>(renderer, mappedInput);
      break;
    case 28:
      next = std::make_unique<WordsActivity>(renderer, mappedInput);
      break;
    case 29:
      next = std::make_unique<StatsActivity>(renderer, mappedInput);
      break;
    default: {
      X3AppsStore& s = X3APPS;
      s.best2048 = 0;
      s.minesBest[0] = s.minesBest[1] = s.minesBest[2] = 0;
      s.fourRowWins = s.fourRowLosses = 0;
      s.sudokuSaved = false;
      s.klondikeSave.clear();
      s.spiderSave.clear();
      s.freecellSave.clear();
      s.klondikeWins = s.spiderWins = 0;
      s.saveToFile();
      requestUpdate();
      return;
    }
  }
  activityManager.pushActivity(std::move(next));
}
