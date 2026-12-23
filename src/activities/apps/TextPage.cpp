#include "TextPage.h"

#include <GfxRenderer.h>

#include <cstring>

TextPage::TextPage(const GfxRenderer& r, const int fontId, const int width, const int pageHeight, const int lineGap,
                   const int supFontId)
    : renderer(r),
      fontId(fontId),
      width(width),
      pageHeight(pageHeight),
      lineH(r.getLineHeight(fontId) + lineGap),
      supFontId(supFontId) {}

int TextPage::markerLen(const char* s, const int len) {
  if (len < 3 || s[0] != '[') return 0;
  int i = 1;
  while (i < len && s[i] >= '0' && s[i] <= '9') ++i;
  return i > 1 && i < len && s[i] == ']' && i <= 4 ? i + 1 : 0;
}

int TextPage::textWidth(const char* s, const int len) const {
  char buf[200];
  int w = 0, run = 0;
  const int n = len < 199 ? len : 199;
  for (int i = 0; i < n;) {
    const int m = supFontId ? markerLen(s + i, n - i) : 0;
    if (m) {
      if (run) {
        buf[run] = 0;
        w += renderer.getTextWidth(fontId, buf);
        run = 0;
      }
      memcpy(buf, s + i + 1, m - 2);
      buf[m - 2] = 0;
      w += renderer.getTextWidth(supFontId, buf) + 1;
      i += m;
    } else {
      buf[run++] = s[i++];
    }
  }
  if (run) {
    buf[run] = 0;
    w += renderer.getTextWidth(fontId, buf);
  }
  return w;
}

bool TextPage::isHeading(const std::string& text, const uint32_t start, const uint32_t end) const {
  if (!supFontId || end <= start || end - start > 60) return false;
  if (end >= text.size() || text[end] != '\n') return false;
  if (end + 1 >= text.size() || text[end + 1] != '\n') return false;                      // blank line after
  if (start >= 2 && !(text[start - 1] == '\n' && text[start - 2] == '\n')) return false;  // and before
  if (start == 1) return false;
  for (uint32_t i = start; i < end; ++i) {
    if (text[i] == '[') return false;
  }
  return true;
}

void TextPage::drawLine(const char* s, const int len, int x, const int y, const bool bold) const {
  char buf[200];
  int run = 0;
  const auto style = bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
  auto flush = [&]() {
    if (!run) return;
    buf[run] = 0;
    renderer.drawText(fontId, x, y, buf, true, style);
    x += renderer.getTextWidth(fontId, buf, style);
    run = 0;
  };
  for (int i = 0; i < len;) {
    const int m = supFontId ? markerLen(s + i, len - i) : 0;
    if (m) {
      flush();
      memcpy(buf, s + i + 1, m - 2);
      buf[m - 2] = 0;
      renderer.drawText(supFontId, x, y, buf, true);
      x += renderer.getTextWidth(supFontId, buf) + 1;
      i += m;
    } else {
      buf[run++] = s[i++];
    }
  }
  flush();
}

uint32_t TextPage::lineEnd(const std::string& text, const uint32_t start, uint32_t& next) const {
  const uint32_t n = text.size();
  uint32_t pos = start;
  while (pos < n && text[pos] == ' ') ++pos;
  if (pos < n && text[pos] == '\n') {
    // One blank line per run of newlines.
    next = pos;
    while (next < n && text[next] == '\n') ++next;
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
  for (int l = 0; l < perPage && pos < n; ++l) {
    uint32_t next;
    const uint32_t end = lineEnd(text, pos, next);
    uint32_t s = pos;
    while (s < end && text[s] == ' ') ++s;
    const int len = end > s ? (end - s < 199 ? end - s : 199) : 0;
    if (len > 0) drawLine(text.c_str() + s, len, x, y + l * lineH, bold || isHeading(text, s, end));
    pos = next;
  }
  return pos;
}
