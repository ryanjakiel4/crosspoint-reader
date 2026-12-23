#include "ScriptureClient.h"

#include <cstdio>

#include "AppNet.h"
#include "BibleData.h"

namespace scripture {

const char* sourceLabel(const Source s) { return s == ESV ? "ESV" : "BSB"; }
const char* sourceNotice(const Source s) {
  return s == ESV ? "Scripture quotations are from the ESV Bible, (c) 2001 by Crossway. Used by permission."
                  : "Berean Standard Bible via YouVersion Platform (public domain).";
}

namespace {

std::string statusError(const int status) {
  char buf[48];
  if (status == 0) return "No connection. Join Wi-Fi and retry.";
  if (status == 401 || status == 403) return "The service rejected the key.";
  if (status == 404) return "Passage not found.";
  if (status == 429) return "Rate limit hit. Try again in a minute.";
  snprintf(buf, sizeof buf, "Server error %d.", status);
  return buf;
}

}  // namespace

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
        "&include-footnotes=false&include-footnote-body=false&include-headings=false&include-short-copyright=false"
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
    const std::string url = std::string("https://api.youversion.com/v1/bibles/3034/passages/") + pid + "?format=text";
    status = appnet::getString(url, {{"X-YVP-App-Key", key}, {"Accept", "application/json"}}, body, 40000);
    if (status != 200) {
      error = statusError(status);
      return false;
    }
    text = appnet::jsonString(body, "content");
  }
  if (text.empty()) {
    error = "Couldn't read the response.";
    return false;
  }
  // Collapse runs of blank lines and trailing "(ESV)".
  std::string clean;
  clean.reserve(text.size());
  int newlines = 0;
  for (const char c : text) {
    if (c == '\n') {
      if (++newlines <= 1) clean.push_back('\n');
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
  body.clear();
  status = appnet::getString("https://api.youversion.com/v1/bibles/3034/passages/" + passageId + "?format=text", h,
                             body, 8000);
  if (status == 200) {
    text = appnet::jsonString(body, "content");
    reference = appnet::jsonString(body, "reference");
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
