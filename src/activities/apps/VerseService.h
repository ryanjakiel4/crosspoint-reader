#pragma once
#include <string>

class GfxRenderer;

// Verse of the day on the sleep screen. Two sources: the built-in World English Bible list
// (always available, rendered as text) and YouVersion's daily verse art (needs the app key and
// Wi-Fi; downloaded as JPEG and converted to /sleep.bmp). Both set the sleep screen mode to
// Custom so the image shows.
namespace votd {

struct BuiltIn {
  const char* ref;
  const char* text;
};
extern const BuiltIn VERSES[];
extern const int VERSE_COUNT;
int todayIndex();

// Draws a verse card into the framebuffer (full screen) and writes it to /sleep.bmp. Returns
// true on success. The caller refreshes its own screen afterwards.
bool writeTextSleepScreen(GfxRenderer& renderer, const char* reference, const char* text, const char* footer);
// Downloads the YouVersion art for today's verse and converts it into /sleep.bmp. Fills `error`
// when it fails. `reference`/`text` get the verse (may be empty when the API has no text).
bool writeArtSleepScreen(const std::string& yvpKey, std::string& reference, std::string& text, std::string& error);
// Daily refresh at sleep entry (called from the sleep path with Wi-Fi up): art if a key is set,
// else the built-in verse as text. Does nothing when today's screen was already written.
void refreshIfDue(GfxRenderer& renderer, bool networkUp);
void setSleepModeCustom();

}  // namespace votd
