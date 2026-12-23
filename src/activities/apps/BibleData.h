#pragma once
#include <cstdint>

// The 66 books: names, chapter counts and USFM codes (for YouVersion passage ids).
namespace bible {

constexpr int BOOKS = 66, PSALMS = 18, PROVERBS = 19;
const char* bookName(int book);
int chapters(int book);
const char* usfm(int book);
// "Psalm 23" / "John 3" into out (cap bytes).
void reference(int book, int chapter, char* out, int cap);
// "JHN.3"
void passageId(int book, int chapter, char* out, int cap);
// Day of year 1..366 and yyyymmdd for the current local time.
int dayOfYear();
long todayNumber();

}  // namespace bible
