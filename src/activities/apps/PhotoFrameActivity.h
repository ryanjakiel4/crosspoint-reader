#pragma once
#include <cstdint>
#include <string>

#include "X3AppActivity.h"

// Photo frame: full-screen photos from the SD card's /Photos folder (BMP, JPEG, PNG), changed
// on a timer. B1 / B2 previous / next, S1 settings, S2 exits. Photos are converted once into
// panel-sized BMPs under /.crosspoint/x3frame so later shows are fast. The device stays awake
// while the frame is open.
class PhotoFrameActivity final : public X3AppActivity {
 public:
  PhotoFrameActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : X3AppActivity("PhotoFrame", renderer, mappedInput) {}
  void onEnter() override;
  void onExit() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return phase == Phase::Showing; }

 private:
  enum class Phase : uint8_t { Showing, Settings, Empty };
  static constexpr int MAX_PHOTOS = 200;

  Phase phase = Phase::Empty;
  std::string names[MAX_PHOTOS];
  int count = 0, current = 0;
  bool shuffle = false, fitWhole = false, showName = false;
  int intervalIndex = 4;
  int settingsRow = 0;
  unsigned long lastChange = 0, hintUntil = 0;
  char notice[64] = "";

  void handleInput() override;
  void draw() override;
  SoftKeys softKeys() const override;
  const char* title() const override { return "Photo frame"; }
  const char* subtitle() const override;

  void scan();
  void show(int index);
  void next(int step);
  int intervalSeconds() const;
  bool cachedPath(const std::string& name, char* out, int cap) const;
  void save();
  void drawPhoto();
  void drawSettings();
};
