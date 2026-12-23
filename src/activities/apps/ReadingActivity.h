#pragma once
#include <memory>
#include <string>
#include <vector>

#include "TextPage.h"
#include "X3AppActivity.h"

// Daily Bible reading plan: four tracks (Old Testament, New Testament, Psalms, Proverbs), each with
// its own bookmark, a chapter a day. Today's four chapters are fetched once and kept on the SD card
// so they read offline; "Prefetch tomorrow" fills the next day's too.
class ReadingActivity final : public X3AppActivity {
 public:
  ReadingActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : X3AppActivity("Reading", renderer, mappedInput) {}
  void onEnter() override;
  void onExit() override;

 private:
  enum class Screen : uint8_t { Today, Reader, Menu };
  enum class Load : uint8_t { Idle, Loading, Loaded, Failed };

  Screen screen = Screen::Today;
  Load load = Load::Idle;
  int row = 0, menuRow = 0;
  int track = 0;  // the track being read
  std::string chapterText, error;
  std::vector<uint32_t> pages;
  int page = 0;
  std::unique_ptr<TextPage> pager;
  bool fetchPending = false, prefetchPending = false;
  char notice[64] = "";
  mutable char subtitleBuf[48] = {};

  void handleInput() override;
  void draw() override;
  SoftKeys softKeys() const override;
  const char* title() const override { return "Daily reading"; }
  const char* subtitle() const override;

  int fontId() const;
  static const char* trackName(int t);
  // The chapter a track shows today: the bookmark, or the chapter before it when already read today.
  void todayChapter(int t, int& book, int& chapter) const;
  void advance(int t) const;
  void retreat(int t) const;
  bool readToday(int t) const;
  void markDone(int t);
  void openReader(int t);
  void fetchNow();
  void prefetchTomorrow();
  bool cachePath(int book, int chapter, char* out, int cap) const;
  bool loadCached(int book, int chapter);
  void storeCached(int book, int chapter) const;
  void withWifi(bool prefetch);
  void pressToday();
  void pressReader();
  void pressMenu();
  void enterKey();
  static constexpr int MENU_COUNT = 7;
  const char* menuItem(int i, char* buf, int cap) const;

  void drawToday();
  void drawReader();
  void drawMenu();
};
