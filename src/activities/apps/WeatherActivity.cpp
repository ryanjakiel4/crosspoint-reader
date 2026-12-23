#include "WeatherActivity.h"

#include <HalStorage.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

#include "AppNet.h"
#include "X3AppsStore.h"
#include "activities/network/WifiSelectionActivity.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "fontIds.h"

using K = AppInput;

namespace {
constexpr const char* CACHE = "/.crosspoint/x3weather.bin";
const char* const WEEKDAYS[7] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};

// Reads a JSON array of numbers after `key` into out (cap), nulls as INT16_MIN; returns count.
int numberArray(const std::string& json, const char* key, int16_t* out, const int cap, const float scale) {
  std::string k = "\"";
  k += key;
  k += "\":[";
  size_t p = json.find(k);
  if (p == std::string::npos) return 0;
  p += k.size();
  int n = 0;
  while (p < json.size() && n < cap) {
    while (p < json.size() && (json[p] == ' ' || json[p] == ',')) ++p;
    if (p >= json.size() || json[p] == ']') break;
    if (json.compare(p, 4, "null") == 0) {
      out[n++] = INT16_MIN;
      p += 4;
      continue;
    }
    char* end = nullptr;
    const float v = strtof(json.c_str() + p, &end);
    if (end == json.c_str() + p) break;
    out[n++] = static_cast<int16_t>(v * scale + (v >= 0 ? 0.5f : -0.5f));
    p = end - json.c_str();
  }
  return n;
}

// Reads the hour (or day) part of an ISO time array after `key`: "2026-12-23T14:00".
int timeArray(const std::string& json, const char* key, uint8_t* hourOut, uint8_t* dayOut, uint8_t* wdayOut,
              const int cap) {
  std::string k = "\"";
  k += key;
  k += "\":[";
  size_t p = json.find(k);
  if (p == std::string::npos) return 0;
  p += k.size();
  int n = 0;
  while (p < json.size() && n < cap) {
    p = json.find('"', p);
    if (p == std::string::npos) break;
    const size_t e = json.find('"', p + 1);
    if (e == std::string::npos) break;
    const std::string t = json.substr(p + 1, e - p - 1);
    if (t.size() >= 10) {
      struct tm tmv = {};
      tmv.tm_year = atoi(t.c_str()) - 1900;
      tmv.tm_mon = atoi(t.c_str() + 5) - 1;
      tmv.tm_mday = atoi(t.c_str() + 8);
      tmv.tm_hour = 12;
      const time_t tt = mktime(&tmv);
      struct tm r;
      localtime_r(&tt, &r);
      if (hourOut) hourOut[n] = t.size() >= 13 ? atoi(t.c_str() + 11) : 0;
      if (dayOut) dayOut[n] = tmv.tm_mday;
      if (wdayOut) wdayOut[n] = r.tm_wday;
      ++n;
    }
    p = e + 1;
    const size_t next = json.find_first_of(",]", p);
    if (next == std::string::npos || json[next] == ']') break;
    p = next;
  }
  return n;
}
}  // namespace

void WeatherActivity::onEnter() {
  X3AppActivity::onEnter();
  if (fetchPending || zipPending) {
    const bool zip = zipPending;
    fetchPending = zipPending = false;
    if (zip) {
      if (lookupZip()) fetchForecast();
    } else {
      fetchForecast();
    }
    refreshWhole();
    return;
  }
  screen = Screen::Now;
  if (!haveForecast) loadCache();
  if (X3APPS.weatherZip.empty()) {
    snprintf(notice, sizeof notice, "Set a ZIP code in the menu (Back)");
  } else if (!haveForecast || time(nullptr) - fetchedAt > 3600) {
    withWifi(false);
  }
}

bool WeatherActivity::fahrenheit() const { return X3APPS.weatherUnits == 0; }
int WeatherActivity::temp(const int c10) const { return fahrenheit() ? (c10 * 9 + 1600 + 25) / 50 : (c10 + 5) / 10; }

const char* WeatherActivity::subtitle() const {
  const X3AppsStore& st = X3APPS;
  if (st.weatherName.empty()) return "US ZIP forecast from Open-Meteo";
  if (fetchedAt) {
    const long age = time(nullptr) - fetchedAt;
    if (age < 90) {
      snprintf(subtitleBuf, sizeof subtitleBuf, "%s  |  updated just now", st.weatherName.c_str());
    } else if (age < 3600) {
      snprintf(subtitleBuf, sizeof subtitleBuf, "%s  |  updated %ld min ago", st.weatherName.c_str(), age / 60);
    } else {
      snprintf(subtitleBuf, sizeof subtitleBuf, "%s  |  updated %ld h ago", st.weatherName.c_str(), age / 3600);
    }
  } else {
    snprintf(subtitleBuf, sizeof subtitleBuf, "%s", st.weatherName.c_str());
  }
  return subtitleBuf;
}

X3AppActivity::SoftKeys WeatherActivity::softKeys() const {
  switch (screen) {
    case Screen::Now:
      return {"", "", "Now", "7 days", "Refresh", "Menu"};
    case Screen::Days:
      return {"", "", "Now", "7 days", "Refresh", "Menu"};
    default:
      return {"", "", "Up", "Down", "Choose", "Back"};
  }
}

const char* WeatherActivity::menuItem(const int i, char* buf, const int cap) const {
  const X3AppsStore& st = X3APPS;
  switch (i) {
    case 0:
      return "Back";
    case 1:
      snprintf(buf, cap, "ZIP code: %s", st.weatherZip.empty() ? "set" : st.weatherZip.c_str());
      return buf;
    case 2:
      snprintf(buf, cap, "Units: %s", fahrenheit() ? "F, mph" : "C, km/h");
      return buf;
    case 3:
      return "Refresh now";
    default:
      return "Exit to home";
  }
}

// ---- Network ----

void WeatherActivity::withWifi(const bool lookup) {
  if (appnet::wifiConnected()) {
    if (lookup) {
      if (lookupZip()) fetchForecast();
    } else {
      fetchForecast();
    }
    refreshWhole();
    return;
  }
  (lookup ? zipPending : fetchPending) = true;
  auto wifi = std::make_unique<WifiSelectionActivity>(renderer, mappedInput);
  startActivityForResult(std::move(wifi), [this](const ActivityResult& result) {
    if (result.isCancelled) {
      fetchPending = zipPending = false;
      snprintf(notice, sizeof notice, "No connection%s", haveForecast ? ": showing the last forecast" : "");
      refreshWhole();
    }
  });
}

bool WeatherActivity::lookupZip() {
  X3AppsStore& st = X3APPS;
  snprintf(notice, sizeof notice, "Looking up ZIP %s...", st.weatherZip.c_str());
  requestUpdateAndWait();
  std::string body;
  const int status =
      appnet::getString("https://api.zippopotam.us/us/" + st.weatherZip, {{"Accept", "application/json"}}, body, 4000);
  if (status == 404) {
    snprintf(notice, sizeof notice, "No US place found for ZIP %s", st.weatherZip.c_str());
    return false;
  }
  if (status != 200) {
    snprintf(notice, sizeof notice, "ZIP lookup failed (%d)", status);
    return false;
  }
  const std::string name = appnet::jsonString(body, "place name");
  const std::string state = appnet::jsonString(body, "state abbreviation");
  const std::string lat = appnet::jsonString(body, "latitude");
  const std::string lon = appnet::jsonString(body, "longitude");
  if (name.empty() || lat.empty()) {
    snprintf(notice, sizeof notice, "Unexpected ZIP data");
    return false;
  }
  st.weatherName = state.empty() ? name : name + ", " + state;
  st.weatherLat = atof(lat.c_str());
  st.weatherLon = atof(lon.c_str());
  st.saveToFile();
  return true;
}

bool WeatherActivity::fetchForecast() {
  const X3AppsStore& st = X3APPS;
  if (st.weatherName.empty()) return false;
  snprintf(notice, sizeof notice, "Fetching the forecast...");
  requestUpdateAndWait();
  char url[400];
  snprintf(url, sizeof url,
           "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
           "&current=temperature_2m,apparent_temperature,weather_code,wind_speed_10m,wind_direction_10m,relative_"
           "humidity_2m,is_day"
           "&hourly=temperature_2m,precipitation_probability,weather_code"
           "&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max"
           "&timezone=auto&forecast_days=7&forecast_hours=%d",
           st.weatherLat, st.weatherLon, HOURS);
  std::string body;
  const int status = appnet::getString(url, {{"Accept", "application/json"}}, body, 20000);
  if (status != 200) {
    snprintf(notice, sizeof notice, "%s", status == 0 ? "No connection" : "The weather service did not answer");
    return false;
  }
  if (!parseForecast(body)) {
    snprintf(notice, sizeof notice, "Unexpected forecast data");
    return false;
  }
  fetchedAt = time(nullptr);
  haveForecast = true;
  saveCache();
  notice[0] = 0;
  return true;
}

bool WeatherActivity::parseForecast(const std::string& json) {
  const size_t cur = json.find("\"current\":{");
  if (cur == std::string::npos) return false;
  const size_t curEnd = json.find('}', cur);
  const std::string c = json.substr(cur, curEnd - cur + 1);
  auto num = [&](const char* key) {
    const size_t p = c.find(std::string("\"") + key + "\":");
    return p == std::string::npos ? 0.0f : strtof(c.c_str() + p + strlen(key) + 3, nullptr);
  };
  curC10 = static_cast<int16_t>(num("temperature_2m") * 10);
  feelsC10 = static_cast<int16_t>(num("apparent_temperature") * 10);
  curCode = static_cast<uint8_t>(num("weather_code"));
  windKmh10 = static_cast<uint16_t>(num("wind_speed_10m") * 10);
  windDir = static_cast<uint16_t>(num("wind_direction_10m"));
  humidity = static_cast<uint8_t>(num("relative_humidity_2m"));
  isDay = num("is_day") != 0;
  const std::string t = appnet::jsonString(c, "time");
  snprintf(curTime, sizeof curTime, "%s", t.size() >= 16 ? t.c_str() + 11 : "");

  const size_t hourly = json.find("\"hourly\":{");
  const size_t daily = json.find("\"daily\":{");
  if (hourly == std::string::npos || daily == std::string::npos) return false;
  const std::string h = json.substr(hourly, (daily > hourly ? daily : json.size()) - hourly);
  const std::string d = json.substr(daily);
  int16_t tmp[HOURS];
  uint8_t hh[HOURS];
  hourCount = timeArray(h, "time", hh, nullptr, nullptr, HOURS);
  const int nt = numberArray(h, "temperature_2m", tmp, HOURS, 10);
  for (int i = 0; i < hourCount; ++i) {
    hours[i].hour = hh[i];
    hours[i].tempC10 = i < nt ? tmp[i] : INT16_MIN;
  }
  const int np = numberArray(h, "precipitation_probability", tmp, HOURS, 1);
  for (int i = 0; i < hourCount; ++i) hours[i].pop = i < np && tmp[i] != INT16_MIN ? tmp[i] : -1;
  const int nc = numberArray(h, "weather_code", tmp, HOURS, 1);
  for (int i = 0; i < hourCount; ++i) hours[i].code = i < nc && tmp[i] != INT16_MIN ? tmp[i] : 0;
  // Drop trailing hours without a temperature.
  while (hourCount > 0 && hours[hourCount - 1].tempC10 == INT16_MIN) --hourCount;

  uint8_t md[DAYS], wd[DAYS];
  dayCount = timeArray(d, "time", nullptr, md, wd, DAYS);
  const int ncd = numberArray(d, "weather_code", tmp, DAYS, 1);
  for (int i = 0; i < dayCount; ++i) {
    days[i].monthDay = md[i];
    days[i].weekday = wd[i];
    days[i].code = i < ncd && tmp[i] != INT16_MIN ? tmp[i] : 0;
  }
  const int nmax = numberArray(d, "temperature_2m_max", tmp, DAYS, 10);
  for (int i = 0; i < dayCount; ++i) days[i].maxC10 = i < nmax ? tmp[i] : 0;
  const int nmin = numberArray(d, "temperature_2m_min", tmp, DAYS, 10);
  for (int i = 0; i < dayCount; ++i) days[i].minC10 = i < nmin ? tmp[i] : 0;
  const int npd = numberArray(d, "precipitation_probability_max", tmp, DAYS, 1);
  for (int i = 0; i < dayCount; ++i) days[i].pop = i < npd && tmp[i] != INT16_MIN ? tmp[i] : -1;
  return hourCount > 0 && dayCount > 0;
}

void WeatherActivity::saveCache() const {
  HalFile f;
  if (!Storage.openFileForWrite("X3W", CACHE, f)) return;
  f.write(reinterpret_cast<const uint8_t*>(&fetchedAt), sizeof fetchedAt);
  f.write(reinterpret_cast<const uint8_t*>(&curC10), sizeof curC10);
  f.write(reinterpret_cast<const uint8_t*>(&feelsC10), sizeof feelsC10);
  f.write(&curCode, 1);
  f.write(reinterpret_cast<const uint8_t*>(&windKmh10), sizeof windKmh10);
  f.write(reinterpret_cast<const uint8_t*>(&windDir), sizeof windDir);
  f.write(&humidity, 1);
  const uint8_t day = isDay;
  f.write(&day, 1);
  f.write(reinterpret_cast<const uint8_t*>(curTime), sizeof curTime);
  const uint8_t hc = hourCount, dc = dayCount;
  f.write(&hc, 1);
  f.write(reinterpret_cast<const uint8_t*>(hours), sizeof hours);
  f.write(&dc, 1);
  f.write(reinterpret_cast<const uint8_t*>(days), sizeof days);
  f.close();
}

bool WeatherActivity::loadCache() {
  HalFile f;
  if (!Storage.openFileForRead("X3W", CACHE, f)) return false;
  bool ok = f.read(reinterpret_cast<uint8_t*>(&fetchedAt), sizeof fetchedAt) == sizeof fetchedAt;
  ok = ok && f.read(reinterpret_cast<uint8_t*>(&curC10), sizeof curC10) == sizeof curC10;
  ok = ok && f.read(reinterpret_cast<uint8_t*>(&feelsC10), sizeof feelsC10) == sizeof feelsC10;
  ok = ok && f.read(&curCode, 1) == 1;
  ok = ok && f.read(reinterpret_cast<uint8_t*>(&windKmh10), sizeof windKmh10) == sizeof windKmh10;
  ok = ok && f.read(reinterpret_cast<uint8_t*>(&windDir), sizeof windDir) == sizeof windDir;
  ok = ok && f.read(&humidity, 1) == 1;
  uint8_t day = 1;
  ok = ok && f.read(&day, 1) == 1;
  isDay = day != 0;
  ok = ok && f.read(reinterpret_cast<uint8_t*>(curTime), sizeof curTime) == sizeof curTime;
  uint8_t hc = 0, dc = 0;
  ok = ok && f.read(&hc, 1) == 1;
  ok = ok && f.read(reinterpret_cast<uint8_t*>(hours), sizeof hours) == sizeof hours;
  ok = ok && f.read(&dc, 1) == 1;
  ok = ok && f.read(reinterpret_cast<uint8_t*>(days), sizeof days) == sizeof days;
  f.close();
  if (!ok || hc > HOURS || dc > DAYS) return false;
  hourCount = hc;
  dayCount = dc;
  haveForecast = hourCount > 0;
  return haveForecast;
}

void WeatherActivity::enterZip() {
  auto kb = std::make_unique<KeyboardEntryActivity>(renderer, mappedInput, "US ZIP code", X3APPS.weatherZip, 5);
  startActivityForResult(std::move(kb), [this](const ActivityResult& result) {
    screen = Screen::Now;
    if (!result.isCancelled) {
      if (const auto* r = std::get_if<KeyboardResult>(&result.data)) {
        std::string z = r->text;
        bool ok = z.size() == 5;
        for (const char ch : z) ok &= ch >= '0' && ch <= '9';
        if (ok) {
          X3APPS.weatherZip = z;
          X3APPS.saveToFile();
          zipPending = true;  // resolved in onEnter after the keyboard closes
          return;
        }
        snprintf(notice, sizeof notice, "A ZIP code has 5 digits");
      }
    }
    refreshWhole();
  });
}

// ---- Input ----

void WeatherActivity::handleInput() {
  switch (screen) {
    case Screen::Now:
    case Screen::Days:
      if (keys.pressed(K::B3)) {
        screen = Screen::Now;
      } else if (keys.pressed(K::B4)) {
        screen = Screen::Days;
      } else if (keys.pressed(K::S1)) {
        if (X3APPS.weatherZip.empty()) {
          enterZip();
        } else {
          withWifi(X3APPS.weatherName.empty());
        }
        return;
      } else if (keys.released(K::S2)) {
        menuRow = 0;
        screen = Screen::Menu;
      } else {
        return;
      }
      refreshWhole();
      break;
    case Screen::Menu:
      if (keys.repeat(K::B4)) {
        menuRow = (menuRow + 1) % MENU_COUNT;
      } else if (keys.repeat(K::B3)) {
        menuRow = (menuRow + MENU_COUNT - 1) % MENU_COUNT;
      } else if (keys.released(K::S2)) {
        screen = Screen::Now;
      } else if (keys.pressed(K::S1)) {
        switch (menuRow) {
          case 0:
            screen = Screen::Now;
            break;
          case 1:
            enterZip();
            return;
          case 2:
            X3APPS.weatherUnits = X3APPS.weatherUnits ? 0 : 1;
            X3APPS.saveToFile();
            break;
          case 3:
            screen = Screen::Now;
            withWifi(X3APPS.weatherName.empty());
            return;
          default:
            finish();
            return;
        }
      } else {
        return;
      }
      refreshWhole();
      break;
  }
}

// ---- Weather codes and icons ----

const char* WeatherActivity::label(const int code) {
  switch (code) {
    case 0:
      return "Clear";
    case 1:
      return "Mostly clear";
    case 2:
      return "Partly cloudy";
    case 3:
      return "Overcast";
    case 45:
      return "Fog";
    case 48:
      return "Freezing fog";
    case 51:
      return "Light drizzle";
    case 53:
      return "Drizzle";
    case 55:
      return "Heavy drizzle";
    case 56:
    case 57:
      return "Freezing drizzle";
    case 61:
      return "Light rain";
    case 63:
      return "Rain";
    case 65:
      return "Heavy rain";
    case 66:
    case 67:
      return "Freezing rain";
    case 71:
      return "Light snow";
    case 73:
      return "Snow";
    case 75:
      return "Heavy snow";
    case 77:
      return "Snow grains";
    case 80:
      return "Light showers";
    case 81:
      return "Showers";
    case 82:
      return "Heavy showers";
    case 85:
      return "Snow showers";
    case 86:
      return "Heavy snow showers";
    case 95:
      return "Thunderstorm";
    case 96:
    case 99:
      return "Storm with hail";
    default:
      return "Unknown";
  }
}

const char* WeatherActivity::artName(const int code, const bool day) {
  switch (code) {
    case 0:
      return day ? "sun" : "moon";
    case 1:
    case 2:
      return day ? "partlysun" : "partlymoon";
    case 3:
      return "cloud";
    case 45:
    case 48:
      return "fog";
    case 51:
    case 53:
    case 55:
      return "drizzle";
    case 56:
    case 57:
    case 66:
    case 67:
      return "sleet";
    case 61:
    case 63:
    case 65:
    case 80:
    case 81:
    case 82:
      return "rain";
    case 71:
    case 73:
    case 75:
    case 77:
    case 85:
    case 86:
      return "snow";
    case 95:
    case 96:
    case 99:
      return "storm";
    default:
      return "cloud";
  }
}

void WeatherActivity::drawIcon(const int code, const bool day, const int cx, const int cy, const int size) const {
  const char* art = artName(code, day);
  const int r = size / 2;
  auto disc = [&](const int x, const int y, const int rad, const bool ink) {
    renderer.fillRoundedRect(x - rad, y - rad, 2 * rad + 1, 2 * rad + 1, rad, ink ? Color::Black : Color::White);
    renderer.drawRoundedRect(x - rad, y - rad, 2 * rad + 1, 2 * rad + 1, 2, rad, true);
  };
  auto cloud = [&](const int x, const int y, const int s) {
    disc(x - s / 3, y + s / 8, s / 3, false);
    disc(x + s / 4, y + s / 8, s / 3, false);
    disc(x, y - s / 6, s * 2 / 5, false);
    renderer.fillRect(x - s / 3, y + s / 8, s * 7 / 12, s / 3, false);
    renderer.fillRect(x - s / 3, y + s / 8 + s / 3 - 2, s * 7 / 12, 2, true);
  };
  auto sun = [&](const int x, const int y, const int s) {
    for (int k = 0; k < 8; ++k) {
      const float a = k * 0.7854f;
      const int x1 = x + static_cast<int>(cosf(a) * s * 0.42f), y1 = y + static_cast<int>(sinf(a) * s * 0.42f);
      const int x2 = x + static_cast<int>(cosf(a) * s * 0.55f), y2 = y + static_cast<int>(sinf(a) * s * 0.55f);
      renderer.drawLine(x1, y1, x2, y2, 2, true);
    }
    disc(x, y, s * 3 / 10, false);
  };
  auto moon = [&](const int x, const int y, const int s) {
    disc(x, y, s * 3 / 8, true);
    disc(x + s / 5, y - s / 8, s * 3 / 10, false);
    renderer.drawRoundedRect(x + s / 5 - s * 3 / 10, y - s / 8 - s * 3 / 10, 2 * (s * 3 / 10) + 1, 2 * (s * 3 / 10) + 1,
                             2, s * 3 / 10, false);
  };
  auto drops = [&](const int x, const int y, const int n, const bool snow) {
    for (int i = 0; i < n; ++i) {
      const int dx = x - (n - 1) * 8 + i * 16;
      if (snow) {
        renderer.drawLine(dx - 5, y, dx + 5, y, 2, true);
        renderer.drawLine(dx, y - 5, dx, y + 5, 2, true);
        renderer.drawLine(dx - 4, y - 4, dx + 4, y + 4, 1, true);
        renderer.drawLine(dx - 4, y + 4, dx + 4, y - 4, 1, true);
      } else {
        renderer.drawLine(dx + 2, y - 6, dx - 2, y + 6, 3, true);
      }
    }
  };
  if (!strcmp(art, "sun")) {
    sun(cx, cy, size);
  } else if (!strcmp(art, "moon")) {
    moon(cx, cy, size);
  } else if (!strcmp(art, "partlysun")) {
    sun(cx - r / 3, cy - r / 3, size * 2 / 3);
    cloud(cx + r / 5, cy + r / 4, size * 3 / 4);
  } else if (!strcmp(art, "partlymoon")) {
    moon(cx - r / 3, cy - r / 3, size * 2 / 3);
    cloud(cx + r / 5, cy + r / 4, size * 3 / 4);
  } else if (!strcmp(art, "cloud")) {
    cloud(cx, cy, size);
  } else if (!strcmp(art, "fog")) {
    for (int i = 0; i < 4; ++i)
      renderer.drawLine(cx - r + 4, cy - r / 2 + i * (r / 2), cx + r - 4, cy - r / 2 + i * (r / 2), 3, true);
  } else if (!strcmp(art, "drizzle")) {
    cloud(cx, cy - r / 4, size * 3 / 4);
    drops(cx, cy + r * 2 / 3, 2, false);
  } else if (!strcmp(art, "rain")) {
    cloud(cx, cy - r / 4, size * 3 / 4);
    drops(cx, cy + r * 2 / 3, 3, false);
  } else if (!strcmp(art, "sleet")) {
    cloud(cx, cy - r / 4, size * 3 / 4);
    drops(cx - 10, cy + r * 2 / 3, 1, false);
    drops(cx + 12, cy + r * 2 / 3, 1, true);
  } else if (!strcmp(art, "snow")) {
    cloud(cx, cy - r / 4, size * 3 / 4);
    drops(cx, cy + r * 2 / 3, 3, true);
  } else {
    cloud(cx, cy - r / 4, size * 3 / 4);
    const int xs[5] = {cx + 6, cx - 6, cx + 2, cx - 8, cx + 4};
    const int ys[5] = {cy + r / 4, cy + r / 2 + 2, cy + r / 2 + 2, cy + r, cy + r / 2 + 6};
    renderer.drawLine(xs[0], ys[0], xs[1], ys[1], 3, true);
    renderer.drawLine(xs[1], ys[1], xs[2], ys[2], 3, true);
    renderer.drawLine(xs[2], ys[2], xs[3], ys[3], 3, true);
    (void)ys[4];
    (void)xs[4];
  }
}

// ---- Drawing ----

void WeatherActivity::draw() {
  switch (screen) {
    case Screen::Days:
      drawDays();
      break;
    case Screen::Menu:
      drawNow();
      drawMenu();
      break;
    default:
      drawNow();
      break;
  }
}

void WeatherActivity::drawNow() {
  const Rect c = content();
  char buf[64];
  if (!haveForecast) {
    textCentered(UI_12_FONT_ID, Rect{0, c.y + c.height / 2 - 40, c.width, 24},
                 X3APPS.weatherZip.empty() ? "No place set yet." : "No forecast yet.", true, true);
    textCentered(UI_10_FONT_ID, Rect{0, c.y + c.height / 2 - 10, c.width, 20},
                 X3APPS.weatherZip.empty() ? "Select enters a ZIP code." : "Select fetches it.");
    text(UI_10_FONT_ID, 24, c.y + c.height - 30, notice, true, true);
    return;
  }
  int y = c.y + 10;
  drawIcon(curCode, isDay, 90, y + 60, 110);
  snprintf(buf, sizeof buf, "%d", temp(curC10));
  renderer.drawText(NOTOSANS_18_FONT_ID, 170, y + 10, buf, true, EpdFontFamily::BOLD);
  const int tw = textWidth(NOTOSANS_18_FONT_ID, buf, true);
  text(UI_12_FONT_ID, 174 + tw, y + 14, fahrenheit() ? "F" : "C", true, true);
  text(UI_12_FONT_ID, 170, y + 52, label(curCode), true, true);
  snprintf(buf, sizeof buf, "Feels like %d", temp(feelsC10));
  text(UI_10_FONT_ID, 170, y + 80, buf);
  const int wind = fahrenheit() ? (windKmh10 * 10 + 8046) / 16093 : (windKmh10 + 5) / 10;
  static const char* const DIRS[8] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
  snprintf(buf, sizeof buf, "Wind %d %s from %s  |  humidity %d%%", wind, fahrenheit() ? "mph" : "km/h",
           DIRS[((windDir + 22) / 45) % 8], humidity);
  text(UI_10_FONT_ID, 170, y + 102, buf);
  y += 140;
  renderer.fillRect(24, y, c.width - 48, 2, true);
  y += 10;
  text(UI_10_FONT_ID, 24, y, "NEXT HOURS", true, true);
  y += 24;
  // Eight hours in a row (every third hour).
  const int cols = 8, cw = (c.width - 48) / cols;
  int shown = 0;
  for (int i = 0; i < hourCount && shown < cols; i += 3, ++shown) {
    const int x = 24 + shown * cw;
    const Hour& h = hours[i];
    snprintf(buf, sizeof buf, "%d%s", h.hour % 12 == 0 ? 12 : h.hour % 12, h.hour < 12 ? "a" : "p");
    textCentered(UI_10_FONT_ID, Rect{x, y, cw, 20}, buf, true, true);
    drawIcon(h.code, h.hour >= 7 && h.hour < 19, x + cw / 2, y + 48, 36);
    snprintf(buf, sizeof buf, "%d", temp(h.tempC10));
    textCentered(UI_10_FONT_ID, Rect{x, y + 72, cw, 20}, buf);
    if (h.pop >= 0 && h.pop >= 20) {
      snprintf(buf, sizeof buf, "%d%%", h.pop);
      textCentered(SMALL_FONT_ID, Rect{x, y + 92, cw, 16}, buf);
    }
  }
  y += 116;
  renderer.fillRect(24, y, c.width - 48, 2, true);
  y += 10;
  text(UI_10_FONT_ID, 24, y, "THIS WEEK", true, true);
  y += 24;
  const int n = dayCount < 4 ? dayCount : 4;
  for (int i = 0; i < n; ++i) {
    const Day& d = days[i];
    text(UI_12_FONT_ID, 24, y + 8, i == 0 ? "Today" : WEEKDAYS[d.weekday], true, i == 0);
    drawIcon(d.code, true, 150, y + 18, 34);
    text(UI_10_FONT_ID, 190, y + 8, label(d.code));
    snprintf(buf, sizeof buf, "%d / %d", temp(d.maxC10), temp(d.minC10));
    textRight(UI_12_FONT_ID, c.width - 24, y + 8, buf, true, true);
    y += 40;
  }
  text(UI_10_FONT_ID, 24, c.y + c.height - 26, notice, true, true);
}

void WeatherActivity::drawDays() {
  const Rect c = content();
  char buf[64];
  int y = c.y + 10;
  text(UI_10_FONT_ID, 24, y, "7-DAY OUTLOOK", true, true);
  y += 28;
  if (!haveForecast) {
    textCentered(UI_12_FONT_ID, Rect{0, c.y + c.height / 2, c.width, 24}, "No forecast yet.");
    return;
  }
  for (int i = 0; i < dayCount; ++i) {
    const Day& d = days[i];
    const int rowH = 78;
    renderer.drawRect(24, y, c.width - 48, rowH, 2, true);
    snprintf(buf, sizeof buf, "%s %d", i == 0 ? "Today" : WEEKDAYS[d.weekday], d.monthDay);
    text(UI_12_FONT_ID, 36, y + 10, buf, true, true);
    text(UI_10_FONT_ID, 36, y + 40, label(d.code));
    drawIcon(d.code, true, 250, y + rowH / 2, 50);
    snprintf(buf, sizeof buf, "%d", temp(d.maxC10));
    textRight(NOTOSANS_18_FONT_ID, c.width - 90, y + 14, buf, true, true);
    snprintf(buf, sizeof buf, "%d", temp(d.minC10));
    textRight(UI_12_FONT_ID, c.width - 36, y + 20, buf);
    if (d.pop >= 20) {
      snprintf(buf, sizeof buf, "rain %d%%", d.pop);
      textRight(UI_10_FONT_ID, c.width - 36, y + 50, buf);
    }
    y += rowH + 6;
  }
  text(UI_10_FONT_ID, 24, c.y + c.height - 26, notice, true, true);
}

void WeatherActivity::drawMenu() {
  const int rowH = 40;
  const Rect in = panel(400, 70 + MENU_COUNT * (rowH + 8), "Weather");
  char buf[48];
  for (int i = 0; i < MENU_COUNT; ++i) {
    drawMenuRow(Rect{in.x, in.y + i * (rowH + 8), in.width, rowH}, menuItem(i, buf, sizeof buf), nullptr, i == menuRow);
  }
}
