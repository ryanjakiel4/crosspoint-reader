#include "AppsActivity.h"

#include "EnclosureActivity.h"
#include "FourRowActivity.h"
#include "Game2048Activity.h"
#include "MinesActivity.h"
#include "OddsActivity.h"
#include "OutbidActivity.h"
#include "RouteActivity.h"
#include "SudokuActivity.h"
#include "X3AppsStore.h"
#include "activities/ActivityManager.h"

namespace fui = freeink::ui;

namespace {
struct AppEntry {
  const char* name;
  const char* blurb;
};
constexpr AppEntry APPS[] = {
    {"Sudoku", "Generated 9x9 puzzles with pencil marks"},
    {"2048", "Slide and merge tiles to reach 2048"},
    {"Four Row", "Drop discs, line up four, beat the AI"},
    {"Mines", "Clear the field without hitting a mine"},
    {"Shortest Route", "Claim dots: shortest S-to-E route wins"},
    {"Outbid", "Secret bids, same units: a bluffing game"},
    {"Enclosure", "Draw lines, close shapes, claim the area"},
    {"The Odds", "Estimate a chance, then watch 200 runs"},
    {"Reset saved games", "Clears bests and the saved Sudoku"},
};
static_assert(sizeof(APPS) / sizeof(APPS[0]) == 9, "AppsActivity::APP_COUNT must match");
}  // namespace

AppsActivity::AppsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("Apps", renderer, mappedInput) {}

void AppsActivity::onEnter() {
  UiListActivity::onEnter();
  X3APPS.loadFromFile();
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
      next = std::make_unique<SudokuActivity>(renderer, mappedInput);
      break;
    case 1:
      next = std::make_unique<Game2048Activity>(renderer, mappedInput);
      break;
    case 2:
      next = std::make_unique<FourRowActivity>(renderer, mappedInput);
      break;
    case 3:
      next = std::make_unique<MinesActivity>(renderer, mappedInput);
      break;
    case 4:
      next = std::make_unique<RouteActivity>(renderer, mappedInput);
      break;
    case 5:
      next = std::make_unique<OutbidActivity>(renderer, mappedInput);
      break;
    case 6:
      next = std::make_unique<EnclosureActivity>(renderer, mappedInput);
      break;
    case 7:
      next = std::make_unique<OddsActivity>(renderer, mappedInput);
      break;
    default: {
      X3AppsStore& s = X3APPS;
      s.best2048 = 0;
      s.minesBest[0] = s.minesBest[1] = s.minesBest[2] = 0;
      s.fourRowWins = s.fourRowLosses = 0;
      s.sudokuSaved = false;
      s.saveToFile();
      requestUpdate();
      return;
    }
  }
  activityManager.pushActivity(std::move(next));
}
