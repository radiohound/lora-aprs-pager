// Why would a memory card not open? The pager reads only FAT (FAT32 for the cards sold today). A card of more than 32 GB usually comes
// formatted exFAT, which then looks exactly like "no card". So when a card does not open, its first sectors are read and looked at.
// Plain C++, tested in test/host/test_cardcheck.cpp.
#pragma once
#include <stdint.h>
#include <string.h>

enum CardFormat : uint8_t { CARD_NO_ANSWER, CARD_IS_EXFAT, CARD_IS_NTFS, CARD_IS_FAT, CARD_IS_OTHER };

// What a volume's first sector says it is; CARD_NO_ANSWER here means "not a boot sector of a kind known".
inline CardFormat bootSectorFormat(const uint8_t *s) {
  if (!memcmp(s + 3, "EXFAT   ", 8)) return CARD_IS_EXFAT;
  if (!memcmp(s + 3, "NTFS    ", 8)) return CARD_IS_NTFS;
  if (s[510] == 0x55 && s[511] == 0xAA && (!memcmp(s + 82, "FAT32   ", 8) || !memcmp(s + 54, "FAT1", 4))) return CARD_IS_FAT;
  return CARD_NO_ANSWER;
}
inline uint32_t cardLe32(const uint8_t *p) { return p[0] | (p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
// `read(sector, buffer512)` returns false when the card does not give the sector. The card may be formatted as a whole, or have a partition
// table (MBR, or GPT as a Mac or Windows writes it); the first partition is the one looked at.
template <class Read> inline CardFormat cardFormat(Read read) {
  uint8_t s[512];
  if (!read(0, s)) return CARD_NO_ANSWER;
  CardFormat f = bootSectorFormat(s); if (f != CARD_NO_ANSWER) return f;
  if (s[510] != 0x55 || s[511] != 0xAA) return CARD_IS_OTHER;
  uint32_t start = 0; uint8_t type = 0;
  for (int i = 0; i < 4 && !start; i++) { const uint8_t *e = s + 446 + 16 * i; if (e[4]) { type = e[4]; start = cardLe32(e + 8); } }
  if (type == 0xEE) {                                          // GPT: the entries start at sector 2; a partition's first sector is at byte 32
    if (!read(2, s)) return CARD_IS_OTHER;
    start = 0;
    for (int i = 0; i < 4 && !start; i++) { const uint8_t *e = s + 128 * i; bool used = false; for (int k = 0; k < 16; k++) used |= e[k] != 0;
      if (used && !cardLe32(e + 36)) { uint32_t at = cardLe32(e + 32); uint8_t b[512]; if (read(at, b) && bootSectorFormat(b) != CARD_NO_ANSWER) start = at; } }
  }
  if (!start || !read(start, s)) return CARD_IS_OTHER;
  f = bootSectorFormat(s); return f == CARD_NO_ANSWER ? CARD_IS_OTHER : f;
}
// What to tell the user (empty when the card did not answer at all: there may be none).
inline const char *cardFormatMessage(CardFormat f) {
  switch (f) {
    case CARD_IS_EXFAT: return "Card is exFAT: format it FAT32";
    case CARD_IS_NTFS: return "Card is NTFS: format it FAT32";
    case CARD_IS_OTHER: return "Card is not FAT32: format it FAT32";
    case CARD_IS_FAT: return "FAT card did not open: check it";
    default: return "";
  }
}
