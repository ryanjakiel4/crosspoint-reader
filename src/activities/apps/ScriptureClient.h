#pragma once
#include <string>

// Chapter text from the ESV API (api.esv.org, needs the user's token) or the YouVersion
// Platform API (api.youversion.com, needs an app key): the NIV (id 111, needs Biblica's licence
// accepted in the portal) or the public-domain Berean Standard Bible (id 3034). Text comes back as
// plain prose with "[n]" verse markers and section headings on their own line between blank lines.
namespace scripture {

enum Source : uint8_t { ESV = 0, NIV = 1, BSB = 2, SOURCE_COUNT };
const char* sourceLabel(Source s);      // "ESV"
const char* sourceMenuLabel(Source s);  // "NIV via YouVersion"
const char* sourceNotice(Source s);     // copyright line
const char* sourceFooter(Source s);     // one-line credit for the reader
// Whether chapters of this source may be kept on the card. The ESV licence allows a small local
// cache; YouVersion's terms forbid storing licensed text, so the NIV is always read live.
bool storable(Source s);
int youVersionId(Source s);  // 0 for the ESV

// Fetches one chapter. Returns true and fills `text`; otherwise fills `error` with a short message.
bool fetchChapter(Source source, int book, int chapter, const std::string& key, std::string& text, std::string& error);

// Verse of the day from YouVersion: passage id (e.g. "JHN.3.16"), its text (in the chosen YouVersion
// translation, else the BSB) and the art URL (empty when none). Needs the app key.
bool fetchVerseOfTheDay(const std::string& key, std::string& passageId, std::string& reference, std::string& text,
                        std::string& imageUrl, std::string& error);

}  // namespace scripture
