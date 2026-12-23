#pragma once
#include <cstdint>

namespace trivia {

enum Section : uint8_t { LAW, HISTORY, WISDOM, PROPHETS, GOSPELS, CHURCH, SECTION_COUNT };
const char* sectionName(int s);
const char* sectionShort(int s);

struct Question {
  uint8_t section;
  uint8_t level;  // 1 easy, 2 medium, 3 hard
  const char* question;
  const char* answer;
  const char* wrong[3];
  const char* ref;
  const char* fact;
};

extern const Question BANK[];
extern const int BANK_COUNT;

}  // namespace trivia
