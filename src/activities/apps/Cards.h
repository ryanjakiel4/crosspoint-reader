#pragma once
#include <cstdint>

class GfxRenderer;

// Playing cards shared by the card games: a 52-card deck with a bridge-ish suit order (clubs,
// diamonds, spades, hearts), bit-set hands, the four-seat trick, and the 1-bit card drawing
// (black suits solid, red suits hollow, since the panel has no colour).
namespace cards {

enum Suit : uint8_t { Clubs = 0, Diamonds = 1, Spades = 2, Hearts = 3 };

struct Card {
  uint8_t rank = 0;  // 2..14 (11 J, 12 Q, 13 K, 14 A); 0 = none
  uint8_t suit = 0;
  bool valid() const { return rank >= 2 && rank <= 14; }
  int low() const { return rank == 14 ? 1 : rank; }  // ace-low value for the solitaires
  int index() const { return suit * 13 + rank - 2; }
  bool operator==(const Card& o) const { return rank == o.rank && suit == o.suit; }
  bool operator!=(const Card& o) const { return !(*this == o); }
};

inline Card fromIndex(const int i) { return Card{static_cast<uint8_t>(i % 13 + 2), static_cast<uint8_t>(i / 13)}; }
inline Card lowCard(const int low, const int suit) {
  return Card{static_cast<uint8_t>(low == 1 ? 14 : low), static_cast<uint8_t>(suit)};
}
inline bool isRed(const int suit) { return suit == Diamonds || suit == Hearts; }
const char* rankLabel(int rank);
const char* suitName(int suit);
// "Q" + suit letter, e.g. "QS", for messages.
void shortName(Card c, char* out);

// A set of cards as a 52-bit mask.
struct Set {
  uint64_t bits = 0;
  static constexpr uint64_t FULL = (1ULL << 52) - 1;
  static Set suit(const int s) { return Set{0x1FFFULL << (s * 13)}; }

  int count() const { return __builtin_popcountll(bits); }
  bool empty() const { return bits == 0; }
  bool contains(const Card c) const { return c.valid() && (bits >> c.index()) & 1; }
  void insert(const Card c) { bits |= 1ULL << c.index(); }
  void remove(const Card c) { bits &= ~(1ULL << c.index()); }
  Set operator|(const Set o) const { return Set{bits | o.bits}; }
  Set operator&(const Set o) const { return Set{bits & o.bits}; }
  Set minus(const Set o) const { return Set{bits & ~o.bits}; }
  Set minus(const Card c) const { return Set{bits & ~(1ULL << c.index())}; }
  Set of(const int s) const { return *this & suit(s); }
  int countSuit(const int s) const { return of(s).count(); }
  bool has(const int s) const { return !of(s).empty(); }
  // Lowest / highest by index: meaningful within one suit.
  Card lowest() const { return bits ? fromIndex(__builtin_ctzll(bits)) : Card{}; }
  Card highest() const { return bits ? fromIndex(63 - __builtin_clzll(bits)) : Card{}; }
  Set above(const int rank, const int s) const {
    const uint64_t hi = 0x1FFFULL & ~((1ULL << (rank - 1)) - 1);
    return Set{bits & (hi << (s * 13))};
  }
  Set below(const int rank, const int s) const {
    const uint64_t lo = (1ULL << (rank - 2)) - 1;
    return Set{bits & (lo << (s * 13))};
  }
  // Fills out[] in index order; returns the count.
  int list(Card* out, int cap) const;
};

// The trick on the table: who led and the cards in play order.
struct Trick {
  uint8_t leader = 0;
  uint8_t count = 0;
  Card played[4];
  bool complete() const { return count == 4; }
  int seatAt(const int i) const { return (leader + i) & 3; }
  int ledSuit() const { return count ? played[0].suit : -1; }
  // Card played by seat, or an invalid card.
  Card cardOf(const int seat) const {
    const int i = (seat - leader + 4) & 3;
    return i < count ? played[i] : Card{};
  }
  // Position (play order) of the card currently winning; trump -1 for none.
  int winningIndex(int trump) const;
  int winningSeat(const int trump) const { return seatAt(winningIndex(trump)); }
  Card winningCard(const int trump) const { return count ? played[winningIndex(trump)] : Card{}; }
};

// Shuffle a full deck with the xorshift RNG and deal 13 to each seat.
struct Rng;
void deal4(uint32_t seed, Set hands[4]);

// Display order for a hand: by suit (clubs, diamonds, spades, hearts) then rank, or by rank.
int sortedHand(Set hand, bool byRank, Card* out);

extern const char* const SEAT_NAMES[4];  // You, West, North, East
extern const char* const SEAT_SHORT[4];  // S W N E

// ---- Drawing ----

struct Style {
  bool inverted = false;     // cursor card: black with white ink
  bool highlighted = false;  // thick border
  bool dimmed = false;       // not playable right now
  bool pip = true;           // centre pip when the card is tall enough
  bool lifted = false;       // drop shadow (picked-up run)
  int border = 2;
};

// Suit symbol of about `size` px, centred on (cx, cy). Red suits hollow.
void drawSuit(const GfxRenderer& r, int suit, int cx, int cy, int size, bool ink);
void drawCard(const GfxRenderer& r, Card c, int x, int y, int w, int h, const Style& st = Style{});
// Plain label card (Wizard / Jester): a letter instead of a rank and suit.
void drawLabelCard(const GfxRenderer& r, const char* label, const char* small, int x, int y, int w, int h,
                   const Style& st = Style{});
void drawCardBack(const GfxRenderer& r, int x, int y, int w, int h, bool selected = false);
void drawEmptySlot(const GfxRenderer& r, int x, int y, int w, int h);
void drawDashedRect(const GfxRenderer& r, int x, int y, int w, int h, int lineWidth, int dash, int gap);
// Destination cursor ring and the "other legal target" dashed mark, drawn just outside the card.
void drawCursorRing(const GfxRenderer& r, int x, int y, int w, int h);
void drawTargetMark(const GfxRenderer& r, int x, int y, int w, int h);

}  // namespace cards
