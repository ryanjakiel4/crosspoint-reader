#pragma once
#include <string>

#include "X3AppActivity.h"

// Verse of the day: a built-in verse for each day (World English Bible) with favourites, plus
// YouVersion's daily verse and art with an app key. B4 puts the verse on the sleep screen.
class VerseActivity final : public X3AppActivity {
 public:
  VerseActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : X3AppActivity("Verse", renderer, mappedInput) {}
  void onEnter() override;

 private:
  enum class Screen : uint8_t { Verse, Favorites, Menu, YouVersion };
  Screen screen = Screen::Verse;
  int index = 0, favRow = 0, menuRow = 0;
  std::string yvRef, yvText, yvError;
  bool yvArtPending = false, yvTextPending = false;
  char notice[64] = "";
  mutable char subtitleBuf[40] = {};

  void handleInput() override;
  void draw() override;
  SoftKeys softKeys() const override;
  const char* title() const override { return "Verse of the day"; }
  const char* subtitle() const override;

  bool isFav(int i) const;
  int favCount() const;
  int favAt(int n) const;
  void setTextSleep();
  void withWifi(bool art);
  void fetchYouVersion(bool art);
  void enterKey();
  static constexpr int MENU_COUNT = 7;
  const char* menuItem(int i, char* buf, int cap) const;

  void drawVerse();
  void drawFavorites();
  void drawMenu();
  void drawYouVersion();
};
