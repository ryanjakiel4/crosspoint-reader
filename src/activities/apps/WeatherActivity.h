#pragma once
#include <cstdint>
#include <string>

#include "X3AppActivity.h"

// Weather for a US ZIP code: current conditions, the next hours and a 7-day outlook from
// Open-Meteo (no API key), the ZIP resolved through zippopotam.us. The last forecast is kept on
// the SD card so the app opens offline.
class WeatherActivity final : public X3AppActivity {
 public:
  WeatherActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : X3AppActivity("Weather", renderer, mappedInput) {}
  void onEnter() override;

 private:
  enum class Screen : uint8_t { Now, Days, Menu };
  static constexpr int HOURS = 24, DAYS = 7;

  struct Hour {
    int16_t tempC10 = 0;  // tenths of a degree
    int8_t pop = -1;
    uint8_t code = 0;
    uint8_t hour = 0;  // local hour of day
  };
  struct Day {
    uint8_t code = 0;
    int16_t maxC10 = 0, minC10 = 0;
    int8_t pop = -1;
    uint8_t weekday = 0;  // 0 Sunday
    uint8_t monthDay = 0;
  };

  Screen screen = Screen::Now;
  int menuRow = 0;
  bool haveForecast = false;
  int16_t curC10 = 0, feelsC10 = 0;
  uint8_t curCode = 0;
  uint16_t windKmh10 = 0;
  uint16_t windDir = 0;
  uint8_t humidity = 0;
  bool isDay = true;
  char curTime[20] = "";
  Hour hours[HOURS];
  int hourCount = 0;
  Day days[DAYS];
  int dayCount = 0;
  uint32_t fetchedAt = 0;  // epoch seconds
  bool fetchPending = false, zipPending = false;
  char notice[64] = "";
  mutable char subtitleBuf[48] = {};

  void handleInput() override;
  void draw() override;
  SoftKeys softKeys() const override;
  const char* title() const override { return "Weather"; }
  const char* subtitle() const override;

  bool fahrenheit() const;
  int temp(int c10) const;
  void withWifi(bool lookupZip);
  bool lookupZip();
  bool fetchForecast();
  bool parseForecast(const std::string& json);
  void saveCache() const;
  bool loadCache();
  void enterZip();
  static const char* label(int code);
  static const char* artName(int code, bool day);
  void drawIcon(int code, bool day, int cx, int cy, int size) const;
  static constexpr int MENU_COUNT = 5;
  const char* menuItem(int i, char* buf, int cap) const;

  void drawNow();
  void drawDays();
  void drawMenu();
};
