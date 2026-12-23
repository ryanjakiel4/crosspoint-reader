#include "ScriptureClient.h"

#include <cstdio>
#include <cstdlib>

#include "AppNet.h"
#include "BibleData.h"
#include "X3AppsStore.h"

namespace scripture {

const char* sourceLabel(const Source s) { return s == ESV ? "ESV" : (s == NIV ? "NIV" : "BSB"); }
const char* sourceMenuLabel(const Source s) {
  return s == ESV ? "ESV" : (s == NIV ? "NIV via YouVersion" : "BSB via YouVersion");
}
const char* sourceNotice(const Source s) {
  switch (s) {
    case ESV:
      return "Scripture quotations are from the ESV Bible, (c) 2001 by Crossway. Used by permission.";
    case NIV:
      return "THE HOLY BIBLE, NEW INTERNATIONAL VERSION, NIV. Copyright Biblica, Inc. Via YouVersion.";
    default:
      return "Berean Standard Bible via YouVersion Platform (public domain).";
  }
}
const char* sourceFooter(const Source s) {
  switch (s) {
    case ESV:
      return "ESV (c) 2001 Crossway, used by permission";
    case NIV:
      return "NIV (c) Biblica via YouVersion, read live";
    default:
      return "Berean Standard Bible via YouVersion";
  }
}
bool storable(const Source s) { return s != NIV; }
int youVersionId(const Source s) { return s == ESV ? 0 : (s == NIV ? 111 : 3034); }

namespace {

std::string statusError(const int status) {
  char buf[48];
  if (status == 0) return "No connection. Join Wi-Fi and retry.";
  if (status == 401) return "The service rejected the key.";
  if (status == 403) return "Not allowed: check the key, and for the NIV accept Biblica's licence in the portal.";
  if (status == 404) return "Passage not found.";
  if (status == 429) return "Rate limit hit. Try again in a minute.";
  snprintf(buf, sizeof buf, "Server error %d.", status);
  return buf;
}

}  // namespace

// YouVersion's HTML passage format, reduced to the same plain text the ESV endpoint gives:
// paragraphs ("p", "m", ...) separated by a blank line, poetry lines ("q1", "q2", "d") on their own
// line, verse labels as "[n] ", everything else stripped and entities decoded.
static std::string htmlToText(const std::string& html) {
  std::string out;
  out.reserve(html.size() / 2);
  size_t i = 0;
  const size_t n = html.size();
  auto endsWithNewline = [&out]() { return out.empty() || out.back() == '\n'; };
  auto blankLine = [&]() {
    if (!endsWithNewline()) out.push_back('\n');
    if (out.size() >= 2 && out[out.size() - 2] != '\n') out.push_back('\n');
  };
  bool headingOpen = false;
  while (i < n) {
    const char c = html[i];
    if (c == '<') {
      const size_t close = html.find('>', i);
      if (close == std::string::npos) break;
      const std::string tag = html.substr(i + 1, close - i - 1);
      i = close + 1;
      const bool closing = !tag.empty() && tag[0] == '/';
      const size_t cls = tag.find("class=\"");
      std::string klass = cls == std::string::npos ? "" : tag.substr(cls + 7, tag.find('"', cls + 7) - cls - 7);
      if (tag.compare(0, 3, "div") == 0 && !klass.empty()) {
        // A block starts: poetry/line blocks get a line break, paragraphs a blank line, and a
        // section heading ("s", "s1", "ms", ...) sits alone between blank lines so the pager can
        // draw it bold.
        const bool poetry = klass[0] == 'q' || klass == "d" || klass == "b";
        const bool heading = (klass[0] == 's' && klass != "sp") || klass.compare(0, 2, "ms") == 0 ||
                             klass.compare(0, 2, "mr") == 0 || klass == "r";
        if (poetry) {
          if (!endsWithNewline()) out.push_back('\n');
        } else {
          blankLine();
        }
        headingOpen = heading;
      } else if (closing && tag.compare(0, 4, "/div") == 0) {
        if (headingOpen) {
          blankLine();
          headingOpen = false;
        } else if (!endsWithNewline()) {
          out.push_back('\n');
        }
      } else if (klass == "yv-vlbl") {
        const size_t end = html.find('<', i);
        if (end == std::string::npos) break;
        out += "[" + html.substr(i, end - i) + "] ";
        i = end;
      }
      continue;
    }
    if (c == '&') {
      const size_t semi = html.find(';', i);
      if (semi != std::string::npos && semi - i < 8) {
        const std::string ent = html.substr(i + 1, semi - i - 1);
        i = semi + 1;
        if (ent == "amp") {
          out.push_back('&');
        } else if (ent == "lt") {
          out.push_back('<');
        } else if (ent == "gt") {
          out.push_back('>');
        } else if (ent == "quot") {
          out.push_back('"');
        } else if (ent == "#39" || ent == "apos") {
          out.push_back('\'');
        } else if (ent == "nbsp") {
          out.push_back(' ');
        } else if (ent[0] == '#') {
          const unsigned cp = static_cast<unsigned>(strtoul(ent.c_str() + 1, nullptr, 10));
          if (cp < 0x80) {
            out.push_back(static_cast<char>(cp));
          } else if (cp < 0x800) {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
          } else {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
          }
        }
        continue;
      }
    }
    // Collapse the space that follows a verse label or a line start.
    if (c == ' ' && (out.empty() || out.back() == '\n' || (out.size() >= 2 && out.back() == ' '))) {
      ++i;
      continue;
    }
    out.push_back(c);
    ++i;
  }
  return out;
}

bool fetchChapter(const Source source, const int book, const int chapter, const std::string& key, std::string& text,
                  std::string& error) {
  text.clear();
  if (key.empty()) {
    error = source == ESV ? "No ESV API key: add it in the menu (free at api.esv.org)."
                          : "No YouVersion app key: add it in the menu (free at platform.youversion.com).";
    return false;
  }
  std::string body;
  int status;
  if (source == ESV) {
    char ref[40];
    bible::reference(book, chapter, ref, sizeof ref);
    const std::string url =
        "https://api.esv.org/v3/passage/text/?q=" + appnet::urlEncode(ref) +
        "&include-passage-references=false&include-verse-numbers=true&include-first-verse-numbers=true"
        "&include-footnotes=false&include-footnote-body=false&include-headings=true&include-short-copyright=false"
        "&include-copyright=false&include-passage-horizontal-lines=false&include-heading-horizontal-lines=false"
        "&include-selahs=true&indent-paragraphs=0&indent-poetry=false";
    status = appnet::getString(url, {{"Authorization", "Token " + key}}, body, 40000);
    if (status != 200) {
      error = statusError(status);
      return false;
    }
    text = appnet::jsonFirstArrayString(body, "passages");
  } else {
    char pid[16];
    bible::passageId(book, chapter, pid, sizeof pid);
    const std::string url = "https://api.youversion.com/v1/bibles/" + std::to_string(youVersionId(source)) +
                            "/passages/" + pid + "?format=html&include_headings=true";
    status = appnet::getString(url, {{"X-YVP-App-Key", key}, {"Accept", "application/json"}}, body, 40000);
    if (status != 200) {
      error = statusError(status);
      return false;
    }
    text = htmlToText(appnet::jsonString(body, "content"));
  }
  if (text.empty()) {
    error = "Couldn't read the response.";
    return false;
  }
  // Collapse runs of blank lines to one and drop a trailing "(ESV)".
  std::string clean;
  clean.reserve(text.size());
  int newlines = 0;
  for (const char c : text) {
    if (c == '\n') {
      if (++newlines <= 2) clean.push_back('\n');
      continue;
    }
    newlines = 0;
    if (c == '\r') continue;
    clean.push_back(c);
  }
  while (!clean.empty() && (clean.back() == ' ' || clean.back() == '\n')) clean.pop_back();
  if (clean.size() > 6 && clean.compare(clean.size() - 5, 5, "(ESV)") == 0) {
    clean.resize(clean.size() - 5);
    while (!clean.empty() && (clean.back() == ' ' || clean.back() == '\n')) clean.pop_back();
  }
  text.swap(clean);
  return true;
}

bool fetchVerseOfTheDay(const std::string& key, std::string& passageId, std::string& reference, std::string& text,
                        std::string& imageUrl, std::string& error) {
  passageId.clear();
  reference.clear();
  text.clear();
  imageUrl.clear();
  if (key.empty()) {
    error = "No YouVersion app key.";
    return false;
  }
  const std::vector<appnet::Header> h = {{"X-YVP-App-Key", key}, {"Accept", "application/json"}};
  char url[160];
  snprintf(url, sizeof url, "https://api.youversion.com/v1/verse-of-the-days/%d?language_ranges[]=en",
           bible::dayOfYear());
  std::string body;
  int status = appnet::getString(url, h, body, 4000);
  if (status != 200) {
    error = statusError(status);
    return false;
  }
  passageId = appnet::jsonString(body, "passage_id");
  const std::string imageId = appnet::jsonString(body, "image_id");
  if (passageId.empty()) {
    error = "Couldn't read the verse of the day.";
    return false;
  }
  // The chosen YouVersion translation first (the NIV when selected), else the public-domain BSB.
  const int preferred = youVersionId(static_cast<Source>(X3APPS.bibleSource));
  const int ids[2] = {preferred > 0 ? preferred : 3034, 3034};
  for (int k = 0; k < 2 && text.empty(); ++k) {
    if (k == 1 && ids[1] == ids[0]) break;
    body.clear();
    status = appnet::getString(
        "https://api.youversion.com/v1/bibles/" + std::to_string(ids[k]) + "/passages/" + passageId + "?format=text", h,
        body, 8000);
    if (status == 200) {
      text = appnet::jsonString(body, "content");
      reference = appnet::jsonString(body, "reference");
    }
  }
  if (!imageId.empty()) {
    body.clear();
    status = appnet::getString("https://api.youversion.com/v1/images/" + imageId, h, body, 4000);
    if (status == 200) imageUrl = appnet::jsonString(body, "image_url");
  }
  if (text.empty() && imageUrl.empty()) {
    error = "Verse of the day has no text or art today.";
    return false;
  }
  return true;
}

}  // namespace scripture
