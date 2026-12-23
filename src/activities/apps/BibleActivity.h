#pragma once
#include <memory>
#include <string>
#include <vector>

#include "TextPage.h"
#include "X3AppActivity.h"

// Free Bible reading: pick a book and chapter, fetch the text (ESV with your API token, or the
// Berean Standard Bible through YouVersion with an app key), page through it. B1/B2 page, B3/B4
// chapter, S1 opens pickers, S2 menu. Chapters are fetched live and not stored.
class BibleActivity final : public X3AppActivity {
 public:
  BibleActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : X3AppActivity("Bible", renderer, mappedInput) {}
  // Open straight at a passage (from Trivia's "Read it").
  BibleActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, int book, int chapter)
      : X3AppActivity("Bible", renderer, mappedInput), jumpBook(book), jumpChapter(chapter) {}
  void onEnter() override;
  void onExit() override;

 private:
  enum class Screen : uint8_t { Nav, Books, Chapters, Reader, Menu, Recents, KeyEntry };
  enum class Load : uint8_t { Idle, Loading, Loaded, Failed };

  Screen screen = Screen::Nav;
  Load load = Load::Idle;
  int book = 42, chapter = 1;
  int bookPick = 0, chapterPick = 1, menuRow = 0, recentRow = 0;
  bool chaptersFromBooks = false;
  int jumpBook = -1, jumpChapter = 1;
  std::string chapterText, error;
  std::vector<uint32_t> pages;
  int page = 0;
  std::unique_ptr<TextPage> pager;
  bool fetchPending = false;
  mutable char subtitleBuf[48] = {};

  void handleInput() override;
  void draw() override;
  SoftKeys softKeys() const override;
  const char* title() const override { return "Bible"; }
  const char* subtitle() const override;

  int fontId() const;
  void openReader();
  void fetchNow();
  void stepChapter(int d);
  void stepBook(bool forward);
  void rememberRecent();
  void save();
  void pressNav();
  void pressReader();
  void pressMenu();
  void enterKey();
  const char* menuItem(int i, char* buf, int cap) const;
  static constexpr int MENU_COUNT = 6;

  void drawNav();
  void drawReader();
  void drawPicker(const char* heading, int count, int selected, bool books);
  void drawMenu();
  void drawRecents();
};
