#include "EnclosureActivity.h"

#include <Arduino.h>
#include <esp_random.h>

#include "fontIds.h"

namespace {
const char* LEVELS[3] = {"Easy", "Normal", "Hard"};
constexpr float BOARD_H = 0.9f;
}  // namespace

void EnclosureActivity::onEnter() {
  X3AppActivity::onEnter();
  if (!game) game.reset(new (std::nothrow) EnclosureGame());
}

void EnclosureActivity::onExit() { X3AppActivity::onExit(); }

X3AppActivity::SoftKeys EnclosureActivity::softKeys() const {
  switch (phase) {
    case Phase::Setup:
      return {"< Change", "Change >", "Prev", "Next", "Start", "Exit"};
    case Phase::Playing:
      return {"Left", "Right", "Up", "Down", selected < 0 ? "Select" : "Draw", selected < 0 ? "Menu" : "Cancel"};
    case Phase::Menu:
      return {"", "", "Prev", "Next", "Choose", "Resume"};
    case Phase::Over:
      return {"", "", "", "", "New game", "Menu"};
  }
  return {"", "", "", "", "", ""};
}

const char* EnclosureActivity::subtitle() const {
  if (!game || phase == Phase::Setup) return "Draw lines, close shapes, claim the area";
  snprintf(subtitleBuf, sizeof subtitleBuf, "You %.1f%% · %s %.1f%% · %.1f%% free", game->percent(game->scores[0]),
           vsComputer ? "CPU" : "P2", game->percent(game->scores[1]), game->percent(game->remainingArea()));
  return subtitleBuf;
}

void EnclosureActivity::newGame() {
  if (!game) return;
  game->setup(POINT_CHOICES[pointChoice], bonusTurn, trianglesOnly, esp_random());
  cursor = 0;
  selected = -1;
  message[0] = 0;
  phase = Phase::Playing;
  refreshWhole();
}

void EnclosureActivity::makeMove(const int u, const int v) {
  const int player = game->current;
  const float gained = game->play(u, v);
  selected = -1;
  message[0] = 0;
  if (gained > 0) {
    const bool extra = game->current == player && !game->over;
    snprintf(message, sizeof message, "%s claimed %.1f%%.%s",
             player == 0 ? (vsComputer ? "You" : "Player 1") : (vsComputer ? "Computer" : "Player 2"),
             game->percent(gained), extra ? " Extra turn!" : "");
  }
  if (game->isDead(cursor)) {
    int live[EnclosureGame::MAX_P], n = 0;
    for (int i = 0; i < game->count; ++i)
      if (!game->isDead(i)) live[n++] = i;
    if (n) cursor = live[0];
  }
  if (game->over) {
    const char* why = game->endedEarly() ? " The rest can't change the result." : "";
    if (game->winner < 0)
      snprintf(message, sizeof message, "It's a draw!%s", why);
    else
      snprintf(message, sizeof message, "%s!%s",
               game->winner == 0 ? (vsComputer ? "You win" : "Player 1 wins")
                                 : (vsComputer ? "The computer wins" : "Player 2 wins"),
               why);
    phase = Phase::Over;
  }
  refreshWhole();
}

void EnclosureActivity::computerMove() {
  snprintf(message, sizeof message, "The computer is choosing a line…");
  refreshWhole();
  requestUpdateAndWait();
  int u, v;
  if (enclosureai::choose(*game, difficulty, esp_random(), u, v)) makeMove(u, v);
}

void EnclosureActivity::undo() {
  bool undone = game->undo();
  while (undone && vsComputer && game->current != 0) undone = game->undo();
  selected = -1;
  snprintf(message, sizeof message, "Move undone.");
}

void EnclosureActivity::handleInput() {
  using K = AppInput;
  if (!game) return;
  switch (phase) {
    case Phase::Setup:
      if (keys.pressed(K::B3)) {
        setupRow = (setupRow + 5) % 6;
        refreshWhole();
      }
      if (keys.pressed(K::B4)) {
        setupRow = (setupRow + 1) % 6;
        refreshWhole();
      }
      if (keys.pressed(K::B1) || keys.pressed(K::B2)) {
        const int d = keys.pressed(K::B2) ? 1 : -1;
        if (setupRow == 0)
          vsComputer = !vsComputer;
        else if (setupRow == 1 && vsComputer)
          difficulty = (difficulty + d + 3) % 3;
        else if (setupRow == 2)
          pointChoice = (pointChoice + d + 4) % 4;
        else if (setupRow == 3)
          trianglesOnly = !trianglesOnly;
        else if (setupRow == 4)
          bonusTurn = !bonusTurn;
        else {
          newGame();
          return;
        }
        refreshWhole();
      }
      if (keys.released(K::S1)) newGame();
      if (keys.released(K::S2)) finish();
      break;
    case Phase::Playing: {
      int cands[EnclosureGame::MAX_P], cn = 0;
      if (selected >= 0) {
        cn = game->legalTargets(selected, cands);
      } else {
        for (int i = 0; i < game->count; ++i)
          if (!game->isDead(i)) cands[cn++] = i;
      }
      int filtered[EnclosureGame::MAX_P], fn = 0;
      for (int i = 0; i < cn; ++i)
        if (cands[i] != cursor) filtered[fn++] = cands[i];
      int next = -1;
      if (keys.pressed(K::B1))
        next = axiom::navNext(game->points[cursor], axiom::NavDir::Left, game->points, filtered, fn);
      if (keys.pressed(K::B2))
        next = axiom::navNext(game->points[cursor], axiom::NavDir::Right, game->points, filtered, fn);
      if (keys.pressed(K::B3))
        next = axiom::navNext(game->points[cursor], axiom::NavDir::Up, game->points, filtered, fn);
      if (keys.pressed(K::B4))
        next = axiom::navNext(game->points[cursor], axiom::NavDir::Down, game->points, filtered, fn);
      if (next >= 0) {
        cursor = next;
        message[0] = 0;
        refreshWhole();
      }
      if (keys.released(K::S1) && !isComputerTurn()) {
        if (game->isDead(cursor)) {
          snprintf(message, sizeof message, "That point is inside a claimed area.");
          refreshWhole();
        } else if (selected < 0) {
          int t[EnclosureGame::MAX_P];
          if (game->legalTargets(cursor, t) == 0)
            snprintf(message, sizeof message, "No line can start from that point.");
          else {
            selected = cursor;
            message[0] = 0;
          }
          refreshWhole();
        } else if (selected == cursor) {
          selected = -1;
          refreshWhole();
        } else if (const char* why = game->illegalReason(selected, cursor)) {
          snprintf(message, sizeof message, "%s", why);
          refreshWhole();
        } else {
          makeMove(selected, cursor);
          if (isComputerTurn()) computerMove();
        }
      }
      if (keys.released(K::S2)) {
        if (selected >= 0) {
          selected = -1;
          message[0] = 0;
          refreshWhole();
        } else {
          menuRow = 0;
          phase = Phase::Menu;
          refreshWhole();
        }
      }
      break;
    }
    case Phase::Menu:
      if (keys.repeat(K::B3)) {
        menuRow = (menuRow + MENU_COUNT - 1) % MENU_COUNT;
        refreshWhole();
      }
      if (keys.repeat(K::B4)) {
        menuRow = (menuRow + 1) % MENU_COUNT;
        refreshWhole();
      }
      if (keys.released(K::S2)) {
        phase = game->over ? Phase::Over : Phase::Playing;
        refreshWhole();
      }
      if (keys.released(K::S1)) {
        switch (menuRow) {
          case 0:
            phase = game->over ? Phase::Over : Phase::Playing;
            refreshWhole();
            break;
          case 1:
            undo();
            phase = Phase::Playing;
            refreshWhole();
            break;
          case 2:
            phase = Phase::Setup;
            refreshWhole();
            break;
          default:
            finish();
            return;
        }
      }
      break;
    case Phase::Over:
      if (keys.released(K::S1)) {
        phase = Phase::Setup;
        refreshWhole();
      }
      if (keys.released(K::S2)) {
        menuRow = 0;
        phase = Phase::Menu;
        refreshWhole();
      }
      break;
  }
}

int EnclosureActivity::toX(const float x) const {
  const Rect c = content();
  return c.x + 16 + static_cast<int>(x * (c.width - 32));
}

int EnclosureActivity::toY(const float y) const {
  const Rect c = content();
  return c.y + 10 + static_cast<int>(y * (c.width - 32));
}

void EnclosureActivity::draw() {
  const Rect c = content();
  char buf[64];
  if (phase == Phase::Setup) {
    int y = c.y + 24;
    textCentered(NOTOSANS_18_FONT_ID, Rect{c.x, y, c.width, 40}, "Enclosure", true, true);
    y += 50;
    textCentered(UI_10_FONT_ID, Rect{c.x, y, c.width, 24},
                 "Lines can't cross. Close a shape to claim it. Most area wins.");
    y += 36;
    snprintf(buf, sizeof buf, "%d", POINT_CHOICES[pointChoice]);
    const char* labels[6] = {"Mode", "Difficulty", "Points", "Shapes that score", "Extra turn on close", "Start game"};
    const char* values[6] = {vsComputer ? "Vs computer" : "2 players",
                             vsComputer ? LEVELS[difficulty] : "-",
                             buf,
                             trianglesOnly ? "Triangles" : "Any shape",
                             bonusTurn ? "On" : "Off",
                             nullptr};
    for (int i = 0; i < 6; ++i) {
      drawMenuRow(Rect{c.x + 40, y, c.width - 80, 46}, labels[i], values[i], setupRow == i);
      y += 54;
    }
    return;
  }
  if (!game) return;
  const int bw = c.width - 32, bh = static_cast<int>(BOARD_H * bw);
  renderer.drawRect(c.x + 8, c.y + 2, bw + 16, bh + 16, 1, true);
  // Claimed shapes: yours solid, the other side's outlined with a centre mark.
  for (int f = 0; f < game->faceCount; ++f) {
    const EnclosureGame::Face& face = game->faces[f];
    int xs[EnclosureGame::MAX_P], ys[EnclosureGame::MAX_P];
    float cx = 0, cy = 0;
    for (int k = 0; k < face.len; ++k) {
      xs[k] = toX(game->points[face.walk[k]].x);
      ys[k] = toY(game->points[face.walk[k]].y);
      cx += xs[k];
      cy += ys[k];
    }
    if (face.owner == 0) {
      renderer.fillPolygon(xs, ys, face.len, true);
    } else {
      for (int k = 0; k < face.len; ++k) {
        const int j = (k + 1) % face.len;
        renderer.drawLine(xs[k], ys[k], xs[j], ys[j], 2, true);
      }
      renderer.drawRect(static_cast<int>(cx / face.len) - 6, static_cast<int>(cy / face.len) - 6, 12, 12, 2, true);
    }
  }
  for (int i = 0; i < game->edgeCount; ++i) {
    const int player = game->movePlayer[i];
    axiom::playerLine(renderer, toX(game->points[game->edgeU[i]].x), toY(game->points[game->edgeU[i]].y),
                      toX(game->points[game->edgeV[i]].x), toY(game->points[game->edgeV[i]].y),
                      i == game->edgeCount - 1 ? 5 : 3, player);
  }
  if (selected >= 0 && cursor != selected && game->illegalReason(selected, cursor) == nullptr) {
    axiom::playerLine(renderer, toX(game->points[selected].x), toY(game->points[selected].y),
                      toX(game->points[cursor].x), toY(game->points[cursor].y), 1, 2);
  }
  int targets[EnclosureGame::MAX_P], tn = 0;
  if (selected >= 0) tn = game->legalTargets(selected, targets);
  for (int i = 0; i < game->count; ++i) {
    const int x = toX(game->points[i].x), y = toY(game->points[i].y);
    bool isTarget = false;
    for (int k = 0; k < tn; ++k) isTarget |= targets[k] == i;
    if (game->isDead(i))
      axiom::playerDot(renderer, x, y, 5, 3);
    else if (i == selected)
      axiom::playerDot(renderer, x, y, 10, 0);
    else if (isTarget) {
      renderer.fillRoundedRect(x - 8, y - 8, 16, 16, 8, Color::White);
      renderer.drawRoundedRect(x - 8, y - 8, 16, 16, 4, 8, true);
    } else {
      renderer.fillRoundedRect(x - 8, y - 8, 16, 16, 8, Color::White);
      renderer.drawRoundedRect(x - 8, y - 8, 16, 16, 2, 8, true);
    }
  }
  if (phase == Phase::Playing) axiom::brackets(renderer, toX(game->points[cursor].x), toY(game->points[cursor].y), 17);
  const char* status = message[0]         ? message
                       : isComputerTurn() ? "The computer is choosing a line…"
                       : selected < 0     ? "Select picks a point to start a line."
                                          : "Move to a second point and press Select (Back cancels).";
  textCentered(UI_10_FONT_ID, Rect{c.x, c.y + bh + 24, c.width, 24}, status);
  if (phase == Phase::Menu) {
    const char* items[MENU_COUNT] = {"Resume", "Undo", "New game", "Exit to apps"};
    const Rect in = panel(340, 60 + MENU_COUNT * 56, "Enclosure");
    for (int i = 0; i < MENU_COUNT; ++i)
      drawMenuRow(Rect{in.x, in.y + i * 56, in.width, 48}, items[i], nullptr, i == menuRow);
  }
}
