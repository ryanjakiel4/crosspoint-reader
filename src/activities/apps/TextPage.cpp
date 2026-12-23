#include "TextPage.h"

#include <GfxRenderer.h>

#include <cstring>

TextPage::TextPage(const GfxRenderer& r, const int fontId, const int width, const int pageHeight, const int lineGap)
    : renderer(r), fontId(fontId), width(width), pageHeight(pageHeight), lineH(r.getLineHeight(fontId) + lineGap) {}

int TextPage::textWidth(const char* s, const int len) const {
  char buf[200];
  const int n = len < 199 ? len : 199;
  memcpy(buf, s, n);
  buf[n] = 0;
  return renderer.getTextWidth(fontId, buf);
}

uint32_t TextPage::lineEnd(const std::string& text, const uint32_t start, uint32_t& next) const {
  const uint32_t n = text.size();
  uint32_t pos = start;
  while (pos < n && text[pos] == ' ') ++pos;
  if (pos < n && text[pos] == '\n') {
    next = pos + 1;
    return pos;
  }
  uint32_t lineStart = pos, lastFit = pos;
  while (pos < n) {
    // Next word end.
    uint32_t w = pos;
    while (w < n && text[w] != ' ' && text[w] != '\n') ++w;
    if (textWidth(text.c_str() + lineStart, w - lineStart) > width) {
      if (lastFit == lineStart) {
        // A single word wider than the line: break it by bytes.
        uint32_t cut = pos + 1;
        while (cut < w && textWidth(text.c_str() + lineStart, cut - lineStart) <= width) ++cut;
        next = cut > pos + 1 ? cut - 1 : cut;
        return next;
      }
      next = lastFit;
      while (next < n && text[next] == ' ') ++next;
      return lastFit;
    }
    lastFit = w;
    if (w >= n) break;
    if (text[w] == '\n') {
      next = w + 1;
      return w;
    }
    pos = w + 1;
  }
  next = n;
  return lastFit;
}

void TextPage::paginate(const std::string& text, std::vector<uint32_t>& pageStarts) const {
  pageStarts.clear();
  const int perPage = linesPerPage();
  uint32_t pos = 0;
  const uint32_t n = text.size();
  while (pos < n) {
    pageStarts.push_back(pos);
    for (int l = 0; l < perPage && pos < n; ++l) {
      uint32_t next;
      lineEnd(text, pos, next);
      pos = next;
    }
  }
  if (pageStarts.empty()) pageStarts.push_back(0);
}

uint32_t TextPage::draw(const std::string& text, const uint32_t start, const int x, const int y,
                        const bool bold) const {
  const int perPage = linesPerPage();
  uint32_t pos = start;
  const uint32_t n = text.size();
  char buf[200];
  for (int l = 0; l < perPage && pos < n; ++l) {
    uint32_t next;
    const uint32_t end = lineEnd(text, pos, next);
    uint32_t s = pos;
    while (s < end && text[s] == ' ') ++s;
    const int len = end > s ? (end - s < 199 ? end - s : 199) : 0;
    if (len > 0) {
      memcpy(buf, text.c_str() + s, len);
      buf[len] = 0;
      renderer.drawText(fontId, x, y + l * lineH, buf, true, bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR);
    }
    pos = next;
  }
  return pos;
}
