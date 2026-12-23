#include "WordsActivity.h"

#include <esp_random.h>

#include <cstdio>
#include <cstring>
#include <ctime>

#include "TextPage.h"
#include "X3AppsStore.h"
#include "fontIds.h"

using K = AppInput;

namespace {
struct Vocab {
  const char* word;
  const char* pos;
  const char* definition;
  const char* example;
};
const Vocab DECK[46] = {
    {"ephemeral", "adj.", "Lasting for a very short time.",
     "The ephemeral beauty of the cherry blossoms drew crowds every spring."},
    {"ubiquitous", "adj.", "Present or found everywhere.", "Smartphones have become ubiquitous in modern life."},
    {"laconic", "adj.", "Using very few words.", "His laconic reply, \"No.\", ended the debate."},
    {"magnanimous", "adj.", "Generous or forgiving, especially toward a rival.",
     "She was magnanimous in victory, praising her opponent."},
    {"obfuscate", "v.", "To make something unclear or hard to understand.",
     "The report used jargon to obfuscate the real problem."},
    {"pragmatic", "adj.", "Dealing with things sensibly and realistically.",
     "We took a pragmatic approach and fixed the worst issue first."},
    {"quixotic", "adj.", "Idealistic in an unrealistic, impractical way.",
     "His quixotic plan to rebuild the castle by hand amused the town."},
    {"sanguine", "adj.", "Optimistic, especially in a difficult situation.",
     "Despite the delays, the team remained sanguine about launch."},
    {"taciturn", "adj.", "Reserved; saying little.", "The taciturn farmer nodded but said nothing."},
    {"venerate", "v.", "To regard with great respect.", "The village venerates its oldest storyteller."},
    {"wistful", "adj.", "Having a gentle, longing sadness.", "She gave a wistful smile at the old photograph."},
    {"zealous", "adj.", "Showing great energy for a cause.", "The zealous volunteers arrived before dawn."},
    {"alacrity", "n.", "Brisk and cheerful readiness.", "He accepted the invitation with alacrity."},
    {"benevolent", "adj.", "Well-meaning and kindly.", "A benevolent neighbor shoveled every driveway on the street."},
    {"cacophony", "n.", "A harsh, discordant mixture of sounds.", "A cacophony of car horns filled the intersection."},
    {"diligent", "adj.", "Showing care and steady effort in work.", "A diligent student reviews notes every evening."},
    {"eloquent", "adj.", "Fluent and persuasive in speaking or writing.",
     "Her eloquent toast brought the room to tears."},
    {"fastidious", "adj.", "Very attentive to accuracy and detail.",
     "The fastidious editor caught every misplaced comma."},
    {"gregarious", "adj.", "Fond of company; sociable.", "Gregarious by nature, he knew everyone at the party."},
    {"hubris", "n.", "Excessive pride or self-confidence.", "The champion's hubris led him to skip training."},
    {"impetuous", "adj.", "Acting quickly without thought or care.",
     "An impetuous decision left them with a puppy and no plan."},
    {"juxtapose", "v.", "To place side by side for contrast.",
     "The exhibit juxtaposes old maps with satellite images."},
    {"kindle", "v.", "To light or arouse (a fire, an interest).",
     "A single great teacher can kindle a lifelong love of math."},
    {"lucid", "adj.", "Expressed clearly; easy to understand.", "Her lucid explanation made the topic click."},
    {"meticulous", "adj.", "Showing great attention to detail.", "He kept meticulous records of every experiment."},
    {"nostalgia", "n.", "A sentimental longing for the past.", "The old song filled him with nostalgia."},
    {"ostensible", "adj.", "Stated or appearing to be true, but perhaps not actually so.",
     "The ostensible reason for the visit was business."},
    {"perfunctory", "adj.", "Carried out with minimal effort or care.", "He gave the essay a perfunctory glance."},
    {"resilient", "adj.", "Able to recover quickly from difficulty.", "Resilient children bounce back from setbacks."},
    {"serendipity", "n.", "Finding good things by happy chance.",
     "By serendipity, they met at the same bookstore twice."},
    {"tenacious", "adj.", "Holding firmly; persistent.", "The tenacious puppy would not let go of the rope."},
    {"unassuming", "adj.", "Modest; not drawing attention to oneself.",
     "The unassuming cafe served the best soup in town."},
    {"vindicate", "v.", "To clear of blame or prove to be right.", "The new evidence vindicated the accused."},
    {"whimsical", "adj.", "Playfully quaint or fanciful.", "The garden was full of whimsical sculptures."},
    {"amiable", "adj.", "Friendly and pleasant.", "The amiable host greeted each guest by name."},
    {"candor", "n.", "The quality of being open and honest.", "I appreciate your candor about the budget."},
    {"deference", "n.", "Polite respect for someone's wishes or judgment.",
     "In deference to his grandmother, he wore a tie."},
    {"equanimity", "n.", "Calmness, especially under stress.", "She met the bad news with equanimity."},
    {"frugal", "adj.", "Careful and sparing with money or resources.", "A frugal shopper, he always compared prices."},
    {"inquisitive", "adj.", "Eager to learn or know; curious.", "The inquisitive child asked why the sky was blue."},
    {"mitigate", "v.", "To make less severe or painful.", "Planting trees helps mitigate summer heat."},
    {"placate", "v.", "To make someone less angry.", "He tried to placate the customer with a refund."},
    {"reticent", "adj.", "Not revealing one's thoughts readily.", "She was reticent about her plans."},
    {"steadfast", "adj.", "Firm and unwavering in purpose or loyalty.",
     "He remained a steadfast friend through hard years."},
    {"verbose", "adj.", "Using more words than needed.", "The verbose manual buried the one step that mattered."},
    {"astute", "adj.", "Quick to see and understand; shrewd.", "An astute reader noticed the missing page."},
};
const int INTERVALS[7] = {0, 1, 2, 4, 7, 15, 30};
}  // namespace

uint16_t WordsActivity::today() { return static_cast<uint16_t>(time(nullptr) / 86400); }

void WordsActivity::onEnter() {
  X3AppActivity::onEnter();
  flipped = false;
  if (queueCount == 0) buildQueue();
}

const char* WordsActivity::subtitle() const {
  static char buf[48];
  snprintf(buf, sizeof buf, "Due %d  |  learned %d of %d", queueCount, learned(), WORDS);
  return buf;
}

int WordsActivity::learned() const {
  int n = 0;
  for (int i = 0; i < WORDS; ++i) n += X3APPS.wordBox[i] >= 3;
  return n;
}

X3AppActivity::SoftKeys WordsActivity::softKeys() const {
  if (queueCount == 0) return {"", "", "", "", "Study ahead", "Exit"};
  if (!flipped) return {"", "", "", "Skip", "Flip", "Exit"};
  return {"Again", "Good", "Easy", "Skip", "Flip", "Exit"};
}

void WordsActivity::buildQueue() {
  const X3AppsStore& st = X3APPS;
  const uint16_t t = today();
  queueCount = 0;
  uint8_t fresh[WORDS];
  int freshCount = 0;
  for (int i = 0; i < WORDS; ++i) {
    if (st.wordDue[i] == 0) {
      fresh[freshCount++] = i;
    } else if (st.wordDue[i] <= t) {
      queue[queueCount++] = i;
    }
  }
  for (int i = queueCount - 1; i > 0; --i) {
    const int j = esp_random() % (i + 1);
    const uint8_t x = queue[i];
    queue[i] = queue[j];
    queue[j] = x;
  }
  for (int i = 0; i < freshCount && i < 10; ++i) queue[queueCount++] = fresh[i];
}

void WordsActivity::studyAhead() {
  // The ten words due soonest.
  const X3AppsStore& st = X3APPS;
  uint8_t order[WORDS];
  for (int i = 0; i < WORDS; ++i) order[i] = i;
  for (int i = 1; i < WORDS; ++i) {
    const uint8_t v = order[i];
    int j = i - 1;
    while (j >= 0 && st.wordDue[order[j]] > st.wordDue[v]) {
      order[j + 1] = order[j];
      --j;
    }
    order[j + 1] = v;
  }
  queueCount = 0;
  for (int i = 0; i < 10; ++i) queue[queueCount++] = order[i];
  flipped = false;
  snprintf(lastRating, sizeof lastRating, "Studying ahead");
}

void WordsActivity::rate(const int r) {
  if (queueCount == 0) return;
  const int idx = queue[0];
  X3AppsStore& st = X3APPS;
  for (int i = 1; i < queueCount; ++i) queue[i - 1] = queue[i];
  --queueCount;
  int box = st.wordBox[idx];
  if (r == 0) {
    box = 0;
    st.wordDue[idx] = today();
    const int at = queueCount < 3 ? queueCount : 3;
    for (int i = queueCount; i > at; --i) queue[i] = queue[i - 1];
    queue[at] = idx;
    ++queueCount;
    snprintf(lastRating, sizeof lastRating, "Again: back in a few cards");
  } else {
    box = box + (r == 1 ? 1 : 2);
    if (box > 6) box = 6;
    st.wordDue[idx] = today() + INTERVALS[box];
    snprintf(lastRating, sizeof lastRating, "%s: next in %d day%s", r == 1 ? "Good" : "Easy", INTERVALS[box],
             INTERVALS[box] == 1 ? "" : "s");
  }
  st.wordBox[idx] = box;
  ++reviewed;
  flipped = false;
  st.saveToFile();
}

void WordsActivity::handleInput() {
  if (keys.pressed(K::S1)) {
    if (queueCount == 0) {
      studyAhead();
    } else {
      flipped = !flipped;
    }
  } else if (keys.released(K::S2)) {
    finish();
    return;
  } else if (keys.pressed(K::B4) && queueCount) {
    const uint8_t first = queue[0];
    for (int i = 1; i < queueCount; ++i) queue[i - 1] = queue[i];
    queue[queueCount - 1] = first;
    flipped = false;
  } else if (flipped && keys.pressed(K::B1)) {
    rate(0);
  } else if (flipped && keys.pressed(K::B2)) {
    rate(1);
  } else if (flipped && keys.pressed(K::B3)) {
    rate(2);
  } else {
    return;
  }
  refreshWhole();
}

void WordsActivity::draw() {
  const Rect c = content();
  const int x = 28, w = c.width - 56, y0 = c.y + 10, h = c.height - 70;
  if (queueCount == 0) {
    renderer.drawRect(x, y0, w, h, 4, true);
    textCentered(NOTOSANS_18_FONT_ID, Rect{x, y0 + h / 2 - 60, w, 40}, "All caught up!", true, true);
    char buf[48];
    snprintf(buf, sizeof buf, "Reviewed %d today.", reviewed);
    textCentered(UI_12_FONT_ID, Rect{x, y0 + h / 2, w, 24}, buf);
    textCentered(UI_12_FONT_ID, Rect{x, y0 + h / 2 + 30, w, 24}, "Select to study ahead.");
    return;
  }
  const Vocab& v = DECK[queue[0]];
  renderer.fillRect(x + 8, y0 + 8, w, h, true);  // shadow
  renderer.fillRect(x, y0, w, h, false);
  renderer.drawRect(x, y0, w, h, 4, true);
  renderer.fillRect(x, y0, w, 30, true);
  textCentered(UI_10_FONT_ID, Rect{x, y0 + 6, w, 20}, flipped ? "DEFINITION" : "WORD", false, true);
  int y = y0 + 60;
  textCentered(NOTOSANS_18_FONT_ID, Rect{x, y, w, 40}, v.word, true, true);
  y += 48;
  textCentered(UI_12_FONT_ID, Rect{x, y, w, 24}, v.pos);
  y += 40;
  if (flipped) {
    renderer.fillRect(x + w / 2 - 80, y, 160, 3, true);
    y += 20;
    TextPage def(renderer, NOTOSANS_16_FONT_ID, w - 40, 160, 6);
    std::string d(v.definition);
    def.draw(d, 0, x + 20, y);
    y += 130;
    TextPage ex(renderer, NOTOSANS_14_FONT_ID, w - 40, 160, 4);
    std::string e = std::string("\"") + v.example + "\"";
    ex.draw(e, 0, x + 20, y);
  } else {
    textCentered(UI_12_FONT_ID, Rect{x, y + 40, w, 24}, "Recall the meaning, then press Select");
  }
  text(UI_10_FONT_ID, 28, c.y + c.height - 30, lastRating, true, true);
}
