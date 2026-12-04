#include <cstdio>
#include <cstdlib>
#include <map>
#include <array>
#include "cardcheck.h"
static int n = 0;
static void expect(bool ok, const char *what) { n++; if (!ok) { printf("FAIL: %s\n", what); exit(1); } }
typedef std::array<uint8_t, 512> Sec;
static Sec blank() { Sec s; s.fill(0); return s; }
static Sec boot(const char *kind) { Sec s = blank(); s[510] = 0x55; s[511] = 0xAA; if (!strcmp(kind, "FAT32")) memcpy(&s[82], "FAT32   ", 8); else if (!strcmp(kind, "FAT16")) memcpy(&s[54], "FAT16   ", 8); else memcpy(&s[3], kind, 8); return s; }
static Sec mbr(uint8_t type, uint32_t at) { Sec s = blank(); s[510] = 0x55; s[511] = 0xAA; s[450] = type; s[454] = at; s[455] = at >> 8; s[456] = at >> 16; s[457] = at >> 24; return s; }
static CardFormat of(std::map<uint32_t, Sec> d) { return cardFormat([&](uint32_t i, uint8_t *b) { auto it = d.find(i); if (it == d.end()) return false; memcpy(b, it->second.data(), 512); return true; }); }
int main() {
  expect(of({}) == CARD_NO_ANSWER, "no answer");
  expect(of({{0, boot("EXFAT   ")}}) == CARD_IS_EXFAT, "exFAT over the whole card");
  expect(of({{0, mbr(0x07, 2048)}, {2048, boot("EXFAT   ")}}) == CARD_IS_EXFAT, "exFAT in a partition");
  expect(of({{0, mbr(0x07, 65536)}, {65536, boot("NTFS    ")}}) == CARD_IS_NTFS, "NTFS has the same partition type as exFAT");
  expect(of({{0, mbr(0x0C, 2048)}, {2048, boot("FAT32")}}) == CARD_IS_FAT, "FAT32 in a partition");
  expect(of({{0, boot("FAT32")}}) == CARD_IS_FAT, "FAT32 over the whole card");
  expect(of({{0, boot("FAT16")}}) == CARD_IS_FAT, "FAT16");
  expect(of({{0, mbr(0x83, 2048)}, {2048, blank()}}) == CARD_IS_OTHER, "a Linux partition");
  expect(of({{0, blank()}}) == CARD_IS_OTHER, "an unformatted card");
  expect(of({{0, mbr(0x07, 2048)}}) == CARD_IS_OTHER, "partition that cannot be read");
  { Sec g = blank(); g[0] = 1; g[32] = 40; Sec e = blank(); e[0] = 1; e[32] = 0x00; e[33] = 0x08;   // two entries: a small one, then at 2048
    Sec two = g; two[128] = 1; two[160] = 0x00; two[161] = 0x08;
    expect(of({{0, mbr(0xEE, 1)}, {2, e}, {2048, boot("EXFAT   ")}}) == CARD_IS_EXFAT, "exFAT on a GPT card");
    expect(of({{0, mbr(0xEE, 1)}, {2, two}, {40, blank()}, {2048, boot("EXFAT   ")}}) == CARD_IS_EXFAT, "past a first partition that is not a volume");
    expect(of({{0, mbr(0xEE, 1)}}) == CARD_IS_OTHER, "GPT that cannot be read"); }
  expect(!strcmp(cardFormatMessage(CARD_IS_EXFAT), "Card is exFAT: format it FAT32"), "the message");
  expect(!*cardFormatMessage(CARD_NO_ANSWER), "nothing to say when there may be no card");
  printf("all %d card check tests passed\n", n); return 0;
}
