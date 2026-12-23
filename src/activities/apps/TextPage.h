#pragma once
#include <cstdint>
#include <string>
#include <vector>

class GfxRenderer;
struct Rect;

// Word-wrapped pages of a long text in one font, for the Bible readers. Pages are byte offsets
// into the text; each page is re-wrapped when drawn, so only the offsets are kept.
class TextPage {
 public:
  TextPage(const GfxRenderer& r, int fontId, int width, int pageHeight, int lineGap = 4);
  // Splits `text` into pages; pageStarts[i] is the first byte of page i.
  void paginate(const std::string& text, std::vector<uint32_t>& pageStarts) const;
  // Draws one page starting at `start`; returns the byte offset after the last line drawn.
  uint32_t draw(const std::string& text, uint32_t start, int x, int y, bool bold = false) const;
  int lineHeight() const { return lineH; }
  int linesPerPage() const { return pageHeight / lineH; }

 private:
  const GfxRenderer& renderer;
  int fontId, width, pageHeight, lineH;
  // Next line: [start, end) and the offset where the following line begins.
  uint32_t lineEnd(const std::string& text, uint32_t start, uint32_t& next) const;
  int textWidth(const char* s, int len) const;
};
