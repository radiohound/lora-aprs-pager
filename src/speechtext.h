// Reading a message aloud (the message sound "Read it aloud", msgsounds.h): what the pager says, and making it ready for the speaker. The
// speech itself is made on the pager by PicoTTS (src/app/tts.cpp); this part is plain C++, tested in test/host/test_speechtext.cpp.
//  - Call signs are spelled letter by letter in groups ("K 6, A T V, dash 7"), as a synthesiser would otherwise try to say them as words.
//  - Emoticons are said by name (":)" is "smile"), using the same list as the screen (emoticons.h).
//  - Only printable ASCII is passed on, without angle brackets (the engine would take them as commands).
//  - The sound is brought to the same loudness as the other sounds.
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include "emoticons.h"

static const uint32_t SPEECH_RATE_HZ = 16000;           // PicoTTS makes 16 kHz samples, which is what the speaker is set up for (speaker.h)
static const float SPEECH_LOUDER = 1.4f;                // speech peaks this much higher than the other sounds (about 3 dB)
// Between the letters of a call sign: a mark speakCall puts there (a control character, which no message text can carry through speakText),
// made into a pause of this many milliseconds by speakMarked.
static const char SPEECH_GAP_MARK = '\x1f';
static const int SPEECH_LETTER_GAP_MS = 100;
// After who a message is from, before its text: a second mark, a longer pause.
static const char SPEECH_PAUSE_MARK = '\x1e';
static const int SPEECH_SENDER_PAUSE_MS = 700;
// PicoTTS lengthens its own end-of-sentence pause very little for that mark (0 and 2000 ms came out 0.1 s apart). On the T-Deck, where a
// longer pause was asked for, the two parts are therefore spoken one after the other with this much real silence put between them.
#ifdef BOARD_TDECK
static const bool SPEECH_REAL_SILENCE = true;
#else
static const bool SPEECH_REAL_SILENCE = false;
#endif
static const int SPEECH_SPEED = 100;                    // PicoTTS speed, percent of its normal (the pager and tools use it)
// Limits. A received message is a stranger's text: digits and symbols take far longer to say than to write, and the pager can do nothing
// else while it speaks. The message text is cut at SPEECH_MAX_CHARS (after emoticon names), and the sound never exceeds SPEECH_MAX_S.
static const size_t SPEECH_MAX_CHARS = 100;
static const int SPEECH_MAX_S = 20;
static const size_t SPEECH_MAX_SAMPLES = (size_t)SPEECH_RATE_HZ * SPEECH_MAX_S;
// "K6ATV-7" -> "K 6, A T V, dash 7": the call sign in two groups (up to its last digit, then the letters after it), then "dash" and what
// follows it. Lower case letters are said as capitals; anything that is not a letter or digit is left out.
inline std::string speakCall(const char *call) {
  std::string base, ssid; bool dashed = false;
  for (const char *p = call; p && *p; p++) {
    char c = *p;
    if (c == '-') { dashed = true; continue; }
    if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))) continue;
    (dashed ? ssid : base) += c;
  }
  size_t digit = base.find_last_of("0123456789"), split = digit == std::string::npos || digit + 1 >= base.size() ? base.size() : digit + 1;
  auto group = [](const std::string &g) { std::string o; for (char c : g) { if (!o.empty()) { o += SPEECH_GAP_MARK; o += ' '; } o += c; } return o; };
  std::string out = group(base.substr(0, split));
  if (split < base.size()) out += ", " + group(base.substr(split));
  if (!ssid.empty()) {                                        // a number is said as a number ("11" eleven); letters one by one
    std::string t = ssid.find_first_not_of("0123456789") == std::string::npos ? ssid : group(ssid);
    out += out.empty() ? t : ", dash " + t; }
  return out;
}
// The message text made ready to be spoken: emoticons by name, printable ASCII only, runs of spaces made one.
inline std::string speakText(const std::string &text) {
  std::string out; const char *s = text.c_str(); size_t n = text.size();
  auto add = [&](const char *w) { if (!out.empty() && out.back() != ' ') out += ' '; out += w; };
  for (size_t i = 0; i < n;) {
    size_t len = 0; int e = emoticonMatch(s, n, i, &len);
    if (e >= 0) { add(EMOTICONS[e].name); out += ' '; i += len; continue; }
    char c = s[i++];
    if (c < 32 || c > 126 || c == '<' || c == '>') c = ' ';          // PicoTTS reads <...> as commands: none from a message
    if (c == ' ' && (out.empty() || out.back() == ' ')) continue;
    out += c;
  }
  while (!out.empty() && out.back() == ' ') out.pop_back();
  return out;
}
// A highway number the way drivers say it: 101 "one oh one", 152 "one fifty two", 280 "two eighty", 400 "four hundred", 1234 "twelve thirty four".
// One and two digits are left to the synthesiser.
inline std::string speakRouteNumber(const std::string &d) {
  static const char *const ONES[] = {"zero", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine", "ten", "eleven", "twelve", "thirteen",
    "fourteen", "fifteen", "sixteen", "seventeen", "eighteen", "nineteen"};
  static const char *const TENS[] = {"", "", "twenty", "thirty", "forty", "fifty", "sixty", "seventy", "eighty", "ninety"};
  if (d.size() < 3 || d.size() > 4 || d.find_first_not_of("0123456789") != std::string::npos || d[0] == '0') return d;
  int v = atoi(d.c_str()), hi = v / 100, lo = v % 100;
  auto two = [&](int n) { return n < 20 ? std::string(ONES[n]) : std::string(TENS[n / 10]) + (n % 10 ? std::string(" ") + ONES[n % 10] : ""); };
  if (lo == 0) return two(hi) + " hundred";
  return two(hi) + (lo < 10 ? std::string(" oh ") + ONES[lo] : " " + two(lo));
}
// A road name said in full: "N Main St." -> "North Main Street", "St Joseph Ave" -> "Saint Joseph Avenue", "CA 152" -> "State Route 152".
// For road names from the map only (a message is read as its sender wrote it).
inline std::string speakStreet(const char *name) {
  static const char *const TYPE[][2] = {{"st", "Street"}, {"ave", "Avenue"}, {"av", "Avenue"}, {"blvd", "Boulevard"}, {"dr", "Drive"}, {"rd", "Road"}, {"ln", "Lane"},
    {"ct", "Court"}, {"cir", "Circle"}, {"pl", "Place"}, {"ter", "Terrace"}, {"trl", "Trail"}, {"tr", "Trail"}, {"way", "Way"}, {"wy", "Way"}, {"hwy", "Highway"},
    {"pkwy", "Parkway"}, {"pky", "Parkway"}, {"fwy", "Freeway"}, {"expy", "Expressway"}, {"expwy", "Expressway"}, {"sq", "Square"}, {"aly", "Alley"}, {"lp", "Loop"}, {"xing", "Crossing"}};
  static const char *const WORD[][2] = {{"rte", "Route"}, {"rt", "Route"}, {"mt", "Mount"}, {"mtn", "Mountain"}, {"ft", "Fort"}, {"cyn", "Canyon"}, {"crk", "Creek"},
    {"rdg", "Ridge"}, {"vly", "Valley"}, {"spgs", "Springs"}, {"hts", "Heights"}, {"jct", "Junction"}, {"ext", "Extension"}, {"fs", "Forest Service"}, {"co", "County"}};
  static const char *const DIR[][2] = {{"n", "North"}, {"s", "South"}, {"e", "East"}, {"w", "West"}, {"ne", "Northeast"}, {"nw", "Northwest"}, {"se", "Southeast"},
    {"sw", "Southwest"}, {"nb", "northbound"}, {"sb", "southbound"}, {"eb", "eastbound"}, {"wb", "westbound"}};
  static const char *const ROUTE[][2] = {{"i", "Interstate"}, {"us", "U S Highway"}, {"ca", "State Route"}, {"sr", "State Route"}, {"cr", "County Road"}, {"fr", "Forest Road"}};
  std::vector<std::string> w; std::string cur;
  auto digit = [](char c) { return c >= '0' && c <= '9'; };
  for (const char *p = name; p && *p; p++) {
    char c = *p;
    bool split = c == ' ' || c == '.' || (c == '-' && !cur.empty() && cur.size() <= 2 && !digit(cur[0]) && digit(p[1]));   // "I-5", "CA-152"
    if (split) { if (!cur.empty()) w.push_back(cur); cur.clear(); } else if (c >= 32 && c <= 126) cur += c;
  }
  if (!cur.empty()) w.push_back(cur);
  auto low = [](std::string s) { for (char &c : s) if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a'); return s; };
  auto look = [&](const char *const t[][2], size_t n, const std::string &k) -> const char * { std::string l = low(k); for (size_t i = 0; i < n; i++) if (l == t[i][0]) return t[i][1]; return nullptr; };
  #define SS_LOOK(t, k) look(t, sizeof t / sizeof t[0], k)
  size_t n = w.size(); std::vector<std::string> out = w; std::vector<bool> done(n, false);
  auto isNumber = [&](const std::string &x) { if (x.size() > 5) return false; for (char c : x) if (digit(c)) return true; return false; };   // "152", "G8"
  for (size_t i = 0; i + 1 < n; i++) if (isNumber(w[i + 1])) { if (const char *r = SS_LOOK(ROUTE, w[i])) { out[i] = r; done[i] = true; } }
  // directions at the ends: a leading one when a name still follows it, a trailing one after a name or a road type
  if (n >= 3 && !done[0]) if (const char *d = SS_LOOK(DIR, w[0])) { out[0] = d; done[0] = true; }
  if (n >= 3 && !done[n - 1] && !digit(w[n - 1][0])) if (const char *d = SS_LOOK(DIR, w[n - 1])) { out[n - 1] = d; done[n - 1] = true; }
  for (size_t i = 0; i < n; i++) {
    if (done[i]) continue;
    std::string l = low(w[i]); bool first = i == 0 || (i == 1 && done[0]);
    if (first && i + 1 < n && !(i + 2 == n && done[n - 1]) && (l == "st" || l == "dr")) { out[i] = l == "st" ? "Saint" : "Doctor"; continue; }   // "St Joseph", "Dr King"
    if (const char *t = SS_LOOK(TYPE, w[i])) { if (i > 0 || (i + 1 < n && isNumber(w[i + 1]))) { out[i] = t; continue; } }   // "Hwy 152" too
    if (const char *x = SS_LOOK(WORD, w[i])) out[i] = x;
  }
  #undef SS_LOOK
  for (size_t i = 1; i < n; i++) { const std::string &b = out[i - 1];                    // a number after a highway word
    for (const char *r : {"Highway", "Interstate", "Route", "Road"}) if (b.size() >= strlen(r) && !b.compare(b.size() - strlen(r), std::string::npos, r)) { out[i] = speakRouteNumber(out[i]); break; } }
  std::string s; for (auto &x : out) { if (!s.empty()) s += ' '; s += x; }
  return s;
}
// A long message made short enough to say: a character repeated more than three times in a row is said three times, and the text is cut at
// SPEECH_MAX_CHARS (at a space when there is one near), with "and more".
inline std::string speakLimit(const std::string &t) {
  std::string out; int run = 0;
  for (char c : t) { run = (!out.empty() && out.back() == c) ? run + 1 : 1; if (run <= 3) out += c; }
  if (out.size() <= SPEECH_MAX_CHARS) return out;
  size_t cut = out.rfind(' ', SPEECH_MAX_CHARS); if (cut == std::string::npos || cut < SPEECH_MAX_CHARS - 20) cut = SPEECH_MAX_CHARS;
  out.resize(cut); while (!out.empty() && out.back() == ' ') out.pop_back();
  return out + ", and more";
}
// What is said for a received message: who it is from, then the message.
inline std::string speakMessage(const char *from, const std::string &text) {
  std::string t = speakLimit(speakText(text));
  std::string s = "Message from " + speakCall(from) + ".";
  if (!t.empty()) { s += SPEECH_PAUSE_MARK; s += " " + t; }
  return s;
}
// What is handed to PicoTTS: the text, with any remaining angle bracket removed (the engine takes <...> as commands, some of which name
// files), inside the speed setting.
inline std::string speakMarked(const char *text, int letterGapMs = SPEECH_LETTER_GAP_MS, int senderPauseMs = SPEECH_SENDER_PAUSE_MS) {
  std::string t;
  for (const char *p = text; p && *p; p++) {
    if (*p == SPEECH_PAUSE_MARK) { if (senderPauseMs > 0) t += " <break time=\"" + std::to_string(senderPauseMs) + "ms\"/>"; }
    else if (*p == SPEECH_GAP_MARK) { if (letterGapMs > 0) t += " <break time=\"" + std::to_string(letterGapMs) + "ms\"/>"; }
    else t += (*p == '<' || *p == '>') ? ' ' : *p;
  }
  return "<speed level=\"" + std::to_string(SPEECH_SPEED) + "\">" + t + "</speed>";
}
// Cuts a text at the pause after the sender. false (and head = the whole text, tail empty) if there is no mark with something after it.
inline bool speechSplit(const char *text, std::string &head, std::string &tail) {
  const char *m = text ? strchr(text, SPEECH_PAUSE_MARK) : nullptr;
  if (!m || !m[1]) { head = text ? text : ""; tail.clear(); return false; }
  head.assign(text, m - text); tail = m + 1; return true;
}
// While speech is played as it is being made, its highest sample is not known yet, so a fixed gain is used: PicoTTS peaks at up to about
// SPEECH_ENGINE_PEAK. Anything higher is held at the peak.
static const int SPEECH_ENGINE_PEAK = 23000;
// Before playing begins, this much sound is made (or all of it), so that the synthesiser stays ahead of the speaker.
static const size_t SPEECH_LEAD = SPEECH_RATE_HZ * 6 / 10;
inline void speechScale(const int16_t *in, size_t n, int16_t peak, int16_t *out) {
  float top = peak * SPEECH_LOUDER; if (top > 32000) top = 32000;
  float gain = top / SPEECH_ENGINE_PEAK;
  for (size_t i = 0; i < n; i++) { float v = in[i] * gain; if (v > top) v = top; if (v < -top) v = -top; out[i] = (int16_t)lroundf(v); }
}
// The synthesiser's samples brought to the same loudness as the other sounds: the peak made `peak` (louder by at most 4 times: a quiet
// result is brought up, not noise). Samples are appended to `out`.
inline void speechLevel(const int16_t *in, size_t n, int16_t peak, std::vector<int16_t> &out) {
  if (!in || !n) return;
  { float p = peak * SPEECH_LOUDER; peak = (int16_t)(p > 32000 ? 32000 : p); }
  int top = 0; for (size_t i = 0; i < n; i++) { int v = in[i] < 0 ? -in[i] : in[i]; if (v > top) top = v; }
  float gain = top > 0 ? (float)peak / top : 1; if (gain > 4) gain = 4;
  size_t from = out.size(); out.resize(from + n);
  for (size_t i = 0; i < n; i++) { float v = in[i] * gain; if (v > 32767) v = 32767; if (v < -32768) v = -32768; out[from + i] = (int16_t)lroundf(v); }
}
