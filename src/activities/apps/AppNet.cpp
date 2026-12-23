#include "AppNet.h"

#include <WiFi.h>
#include <esp_heap_caps.h>

#include <cstdio>
#include <cstring>

#include "network/HttpDownloader.h"

namespace appnet {

bool wifiConnected() { return WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress(0, 0, 0, 0); }

int getString(const std::string& url, const std::vector<Header>& headers, std::string& out, const size_t cap) {
  if (ESP.getFreeHeap() < HttpDownloader::MIN_TLS_FREE_HEAP ||
      heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) < HttpDownloader::MIN_TLS_MAX_ALLOC) {
    return 0;
  }
  int status = 0;
  HttpDownloader::FetchOptions opt;
  opt.headers = headers;
  opt.statusOut = &status;
  opt.captureErrorBody = true;
  HttpDownloader::fetchUrl(
      url,
      [&](const uint8_t* data, const size_t len) {
        if (out.size() < cap)
          out.append(reinterpret_cast<const char*>(data), len < cap - out.size() ? len : cap - out.size());
        return true;
      },
      opt);
  return status;
}

bool getFile(const std::string& url, const std::string& destPath, const std::vector<Header>& headers) {
  if (ESP.getFreeHeap() < HttpDownloader::MIN_TLS_FREE_HEAP) return false;
  return HttpDownloader::downloadToFile(url, destPath, nullptr, nullptr, "", "", headers) == HttpDownloader::OK;
}

std::string urlEncode(const std::string& s) {
  std::string out;
  char buf[4];
  for (const unsigned char c : s) {
    if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
      out.push_back(c);
    } else if (c == ' ') {
      out.push_back('+');
    } else {
      snprintf(buf, sizeof buf, "%%%02X", c);
      out += buf;
    }
  }
  return out;
}

namespace {

void appendUtf8(std::string& out, uint32_t cp) {
  if (cp < 0x80) {
    out.push_back(static_cast<char>(cp));
  } else if (cp < 0x800) {
    out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else if (cp < 0x10000) {
    out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else {
    out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  }
}

int hex4(const char* p) {
  int v = 0;
  for (int i = 0; i < 4; ++i) {
    const char c = p[i];
    v <<= 4;
    if (c >= '0' && c <= '9') {
      v |= c - '0';
    } else if (c >= 'a' && c <= 'f') {
      v |= c - 'a' + 10;
    } else if (c >= 'A' && c <= 'F') {
      v |= c - 'A' + 10;
    } else {
      return -1;
    }
  }
  return v;
}

// Decodes the JSON string starting at the opening quote at `pos`.
std::string decodeAt(const std::string& json, size_t pos) {
  std::string out;
  if (pos >= json.size() || json[pos] != '"') return out;
  ++pos;
  while (pos < json.size()) {
    const char c = json[pos];
    if (c == '"') break;
    if (c != '\\') {
      out.push_back(c);
      ++pos;
      continue;
    }
    if (pos + 1 >= json.size()) break;
    const char e = json[pos + 1];
    pos += 2;
    switch (e) {
      case 'n':
        out.push_back('\n');
        break;
      case 't':
        out.push_back(' ');
        break;
      case 'r':
        break;
      case 'b':
      case 'f':
        break;
      case 'u': {
        if (pos + 4 > json.size()) return out;
        int cp = hex4(json.c_str() + pos);
        pos += 4;
        if (cp < 0) break;
        if (cp >= 0xD800 && cp <= 0xDBFF && pos + 6 <= json.size() && json[pos] == '\\' && json[pos + 1] == 'u') {
          const int lo = hex4(json.c_str() + pos + 2);
          if (lo >= 0xDC00 && lo <= 0xDFFF) {
            cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
            pos += 6;
          }
        }
        appendUtf8(out, static_cast<uint32_t>(cp));
        break;
      }
      default:
        out.push_back(e);
        break;
    }
  }
  return out;
}

size_t findKey(const std::string& json, const char* key, const size_t from) {
  std::string k = "\"";
  k += key;
  k += "\"";
  size_t p = json.find(k, from);
  if (p == std::string::npos) return p;
  p += k.size();
  while (p < json.size() && (json[p] == ' ' || json[p] == ':' || json[p] == '\n' || json[p] == '\r' || json[p] == '\t'))
    ++p;
  return p;
}

}  // namespace

std::string jsonString(const std::string& json, const char* key, const size_t from) {
  const size_t p = findKey(json, key, from);
  if (p == std::string::npos) return "";
  return decodeAt(json, p);
}

long jsonInt(const std::string& json, const char* key, const size_t from) {
  const size_t p = findKey(json, key, from);
  if (p == std::string::npos) return -1;
  return strtol(json.c_str() + p, nullptr, 10);
}

std::string jsonFirstArrayString(const std::string& json, const char* key) {
  size_t p = findKey(json, key, 0);
  if (p == std::string::npos || p >= json.size() || json[p] != '[') return "";
  ++p;
  while (p < json.size() && json[p] != '"' && json[p] != ']') ++p;
  return decodeAt(json, p);
}

}  // namespace appnet
