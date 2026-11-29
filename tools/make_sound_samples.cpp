// Writes the pager's sounds as .wav files, to listen to on a computer. They come from the same code the pager runs.
//   c++ -std=c++17 -Isrc tools/make_sound_samples.cpp -o make_sound_samples && ./make_sound_samples OUTPUT_FOLDER
#include <cstdio>
#include <string>
#include "msgsounds.h"
#include "tones.h"
static void wav(const std::string &path, const std::vector<int16_t> &s) {
  FILE *f = fopen(path.c_str(), "wb"); if (!f) { perror(path.c_str()); return; }
  auto u32 = [&](uint32_t v) { fwrite(&v, 4, 1, f); }; auto u16 = [&](uint16_t v) { fwrite(&v, 2, 1, f); };
  uint32_t bytes = (uint32_t)s.size() * 2;
  fputs("RIFF", f); u32(36 + bytes); fputs("WAVEfmt ", f); u32(16); u16(1); u16(1); u32(16000); u32(32000); u16(2); u16(16); fputs("data", f); u32(bytes);
  fwrite(s.data(), 2, s.size(), f); fclose(f); printf("%s  %.2f s\n", path.c_str(), s.size() / 16000.0);
}
int main(int argc, char **argv) {
  if (argc < 2) { fprintf(stderr, "usage: make_sound_samples output_folder\n"); return 1; }
  std::string out = argv[1];
  const struct { int kind; const char *file; } M[] = {{MSND_ROBOT, "1-robot-chirps-DEFAULT.wav"}, {MSND_SONAR, "3-sonar-ping.wav"}, {MSND_PAGER, "4-classic-pager.wav"}};
  for (auto &m : M) { std::vector<int16_t> s; makeMsgSound(m.kind, 12000, s); wav(out + "/" + m.file, s); }
  FILE *v = fopen("src/voice_packet.pcm", "rb");
  if (v) { std::vector<int16_t> s; int16_t x; while (fread(&x, 2, 1, v) == 1) s.push_back(x); fclose(v); wav(out + "/2-youve-got-packet.wav", s); }
}
