#pragma once
#include "activities/UiListActivity.h"

// The X3 app hub: a list of the ported X3 Sim apps. Selecting one pushes its activity; Back on the
// list returns to the home screen.
class AppsActivity final : public UiListActivity {
 public:
  AppsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);
  void onEnter() override;

 private:
  static constexpr int APP_COUNT = 31;
  freeink::ui::ListItem rows[APP_COUNT]{};

  int listCount() const override { return APP_COUNT; }
  const char* headerTitle() const override { return "Apps"; }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
};
