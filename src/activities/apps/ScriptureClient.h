#pragma once
#include <string>

// Chapter text from the ESV API (api.esv.org, needs the user's token) or the YouVersion
// Platform API (api.youversion.com, needs an app key; the Berean Standard Bible, id 3034, is
// public domain). Text comes back as plain prose with "[n]" verse markers where the source has them.
namespace scripture {

enum Source : uint8_t { ESV = 0, YouVersion = 1 };
const char* sourceLabel(Source s);
const char* sourceNotice(Source s);

// Fetches one chapter. Returns true and fills `text`; otherwise fills `error` with a short message.
bool fetchChapter(Source source, int book, int chapter, const std::string& key, std::string& text, std::string& error);

// Verse of the day from YouVersion: passage id (e.g. "JHN.3.16"), its text (BSB) and the art URL
// (empty when none). Needs the app key.
bool fetchVerseOfTheDay(const std::string& key, std::string& passageId, std::string& reference, std::string& text,
                        std::string& imageUrl, std::string& error);

}  // namespace scripture
