#include "VerseService.h"

#include <CoverToBmpConverter.h>
#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <HalStorage.h>

#include <cstdio>
#include <cstring>

#include "AppNet.h"
#include "BibleData.h"
#include "CrossPointSettings.h"
#include "ScriptureClient.h"
#include "TextPage.h"
#include "X3AppsStore.h"
#include "fontIds.h"
#include "util/ScreenshotUtil.h"

namespace votd {

// World English Bible (public domain).
const BuiltIn VERSES[] = {
    {"John 3:16",
     "For God so loved the world, that he gave his only born Son, that whoever believes in him should not perish, but "
     "have eternal life."},
    {"Philippians 4:13", "I can do all things through Christ, who strengthens me."},
    {"Proverbs 3:5-6",
     "Trust in Yahweh with all your heart, and don't lean on your own understanding. In all your ways acknowledge him, "
     "and he will make your paths straight."},
    {"Psalm 23:1", "Yahweh is my shepherd: I shall lack nothing."},
    {"Jeremiah 29:11",
     "\"For I know the thoughts that I think toward you,\" says Yahweh, \"thoughts of peace, and not of evil, to give "
     "you hope and a future.\""},
    {"Romans 8:28",
     "We know that all things work together for good for those who love God, for those who are called according to his "
     "purpose."},
    {"Isaiah 40:31",
     "But those who wait for Yahweh will renew their strength. They will mount up with wings like eagles. They will "
     "run, and not be weary. They will walk, and not faint."},
    {"Joshua 1:9",
     "Haven't I commanded you? Be strong and courageous. Don't be afraid. Don't be dismayed, for Yahweh your God is "
     "with you wherever you go."},
    {"Matthew 11:28", "Come to me, all you who labor and are heavily burdened, and I will give you rest."},
    {"Philippians 4:6-7",
     "In nothing be anxious, but in everything, by prayer and petition with thanksgiving, let your requests be made "
     "known to God. And the peace of God, which surpasses all understanding, will guard your hearts and your thoughts "
     "in Christ Jesus."},
    {"Psalm 46:10",
     "Be still, and know that I am God. I will be exalted among the nations. I will be exalted in the earth."},
    {"2 Timothy 1:7", "For God didn't give us a spirit of fear, but of power, love, and self-control."},
    {"Romans 12:2",
     "Don't be conformed to this world, but be transformed by the renewing of your mind, so that you may prove what is "
     "the good, well-pleasing, and perfect will of God."},
    {"Galatians 5:22-23",
     "But the fruit of the Spirit is love, joy, peace, patience, kindness, goodness, faith, gentleness, and "
     "self-control. Against such things there is no law."},
    {"Hebrews 11:1", "Now faith is assurance of things hoped for, proof of things not seen."},
    {"Matthew 6:33",
     "But seek first God's Kingdom and his righteousness; and all these things will be given to you as well."},
    {"Psalm 119:105", "Your word is a lamp to my feet, and a light for my path."},
    {"Proverbs 16:3", "Commit your deeds to Yahweh, and your plans shall succeed."},
    {"Isaiah 41:10",
     "Don't you be afraid, for I am with you. Don't be dismayed, for I am your God. I will strengthen you. Yes, I will "
     "help you. Yes, I will uphold you with the right hand of my righteousness."},
    {"John 14:6",
     "Jesus said to him, \"I am the way, the truth, and the life. No one comes to the Father, except through me.\""},
    {"Romans 5:8", "But God commends his own love toward us, in that while we were yet sinners, Christ died for us."},
    {"Ephesians 2:8-9",
     "For by grace you have been saved through faith, and that not of yourselves; it is the gift of God, not of works, "
     "that no one would boast."},
    {"1 John 4:19", "We love him, because he first loved us."},
    {"Lamentations 3:22-23",
     "It is because of Yahweh's loving kindnesses that we are not consumed, because his mercies don't fail. They are "
     "new every morning. Great is your faithfulness."},
    {"Psalm 118:24", "This is the day that Yahweh has made. We will rejoice and be glad in it!"},
    {"Micah 6:8",
     "He has shown you, O man, what is good. What does Yahweh require of you, but to act justly, to love mercy, and to "
     "walk humbly with your God?"},
    {"Matthew 5:14", "You are the light of the world. A city located on a hill can't be hidden."},
    {"1 Corinthians 13:13", "But now faith, hope, and love remain - these three. The greatest of these is love."},
    {"Psalm 27:1",
     "Yahweh is my light and my salvation. Whom shall I fear? Yahweh is the strength of my life. Of whom shall I be "
     "afraid?"},
    {"John 1:5", "The light shines in the darkness, and the darkness hasn't overcome it."},
    {"James 1:5",
     "But if any of you lacks wisdom, let him ask of God, who gives to all liberally and without reproach; and it will "
     "be given to him."},
    {"1 Peter 5:7", "Casting all your worries on him, because he cares for you."},
    {"Psalm 34:8", "Oh taste and see that Yahweh is good. Blessed is the man who takes refuge in him."},
    {"Hebrews 13:8", "Jesus Christ is the same yesterday, today, and forever."},
    {"Romans 15:13",
     "Now may the God of hope fill you with all joy and peace in believing, that you may abound in hope, in the power "
     "of the Holy Spirit."},
    {"Genesis 1:1", "In the beginning, God created the heavens and the earth."},
    {"Psalm 37:4", "Also delight yourself in Yahweh, and he will give you the desires of your heart."},
    {"2 Corinthians 5:17",
     "Therefore if anyone is in Christ, he is a new creation. The old things have passed away. Behold, all things have "
     "become new."},
};
const int VERSE_COUNT = sizeof(VERSES) / sizeof(VERSES[0]);

int todayIndex() { return (bible::dayOfYear() + static_cast<int>(bible::todayNumber() / 10000) * 7) % VERSE_COUNT; }

void setSleepModeCustom() {
  // Custom sleep screen, and crop (zoom to fill) rather than fit: the verse art is square and the
  // JPEG converter only scales, so the sleep screen's own cover mode decides fill vs letterbox.
  bool changed = false;
  if (SETTINGS.sleepScreen != CrossPointSettings::SLEEP_SCREEN_MODE::CUSTOM) {
    SETTINGS.sleepScreen = CrossPointSettings::SLEEP_SCREEN_MODE::CUSTOM;
    changed = true;
  }
  if (SETTINGS.sleepScreenCoverMode != CrossPointSettings::SLEEP_SCREEN_COVER_MODE::CROP) {
    SETTINGS.sleepScreenCoverMode = CrossPointSettings::SLEEP_SCREEN_COVER_MODE::CROP;
    changed = true;
  }
  if (changed) SETTINGS.saveToFile();
}

bool writeTextSleepScreen(GfxRenderer& renderer, const char* reference, const char* text, const char* footer) {
  const int w = renderer.getScreenWidth(), h = renderer.getScreenHeight();
  renderer.clearScreen();
  renderer.drawRect(18, 18, w - 36, h - 36, 3, true);
  renderer.drawText(UI_10_FONT_ID, 40, 40, "VERSE OF THE DAY", true, EpdFontFamily::BOLD);
  renderer.fillRect(40, 66, w - 80, 2, true);
  // Pick the largest font that fits the frame.
  const int fonts[3] = {NOTOSANS_18_FONT_ID, NOTOSANS_16_FONT_ID, NOTOSANS_14_FONT_ID};
  const int top = 90, bottom = h - 120;
  std::string body(text);
  for (int k = 0; k < 3; ++k) {
    TextPage tp(renderer, fonts[k], w - 88, bottom - top, 8);
    std::vector<uint32_t> pages;
    tp.paginate(body, pages);
    if (pages.size() == 1 || k == 2) {
      tp.draw(body, 0, 44, top);
      break;
    }
  }
  renderer.fillRect(44, h - 100, 40, 3, true);
  renderer.drawText(NOTOSANS_18_FONT_ID, 96, h - 112, reference, true, EpdFontFamily::BOLD);
  if (footer && footer[0]) renderer.drawText(SMALL_FONT_ID, 44, h - 58, footer);
  Storage.remove("/sleep.bmp");
  const bool ok = ScreenshotUtil::saveFramebufferAsBmp("/sleep.bmp", renderer);
  if (ok) {
    setSleepModeCustom();
    X3APPS.votdDate = bible::todayNumber();
    X3APPS.saveToFile();
  }
  return ok;
}

bool writeArtSleepScreen(const std::string& yvpKey, std::string& reference, std::string& text, std::string& error) {
  std::string passageId, imageUrl;
  if (!scripture::fetchVerseOfTheDay(yvpKey, passageId, reference, text, imageUrl, error)) return false;
  if (imageUrl.empty()) {
    error = "No art for today's verse.";
    return false;
  }
  const std::string jpg = "/.crosspoint/votd.jpg";
  Storage.remove(jpg.c_str());
  // YouVersion serves the art as a progressive JPEG, which the on-device decoder can only read at
  // one eighth size (1280 becomes 160 pixels, then smoothed back up: blurry). So the full-size art
  // is fetched through the weserv image proxy, which re-encodes it as a baseline JPEG already
  // cropped to the panel, and the converter then dithers it once at exact size. The direct download
  // stays as the fallback when the proxy is unreachable.
  char size[40];
  snprintf(size, sizeof size, "&w=%d&h=%d", display.getDisplayHeight(), display.getDisplayWidth());
  const std::string proxied = "https://images.weserv.nl/?url=" + appnet::urlEncode(imageUrl + "?size=full") + size +
                              "&fit=cover&output=jpg&q=92";
  bool exact = appnet::getFile(proxied, jpg, {});
  if (!exact && !appnet::getFile(imageUrl + "?size=card", jpg, {})) {
    error = "Could not download the art.";
    return false;
  }
  Storage.remove("/sleep.bmp");
  if (!CoverToBmpConverter::coverFileToBmpFile(jpg, "/sleep.bmp", 0, !exact)) {
    error = "Could not convert the art.";
    return false;
  }
  setSleepModeCustom();
  X3APPS.votdDate = bible::todayNumber();
  X3APPS.saveToFile();
  return true;
}

void refreshIfDue(GfxRenderer& renderer, const bool networkUp) {
  X3AppsStore& st = X3APPS;
  if (!st.votdAuto) return;
  if (st.votdDate == static_cast<uint32_t>(bible::todayNumber())) return;
  if (!st.yvpKey.empty() && networkUp) {
    std::string ref, text, err;
    if (writeArtSleepScreen(st.yvpKey, ref, text, err)) return;
  }
  const BuiltIn& v = VERSES[todayIndex()];
  writeTextSleepScreen(renderer, v.ref, v.text, "World English Bible");
}

}  // namespace votd
