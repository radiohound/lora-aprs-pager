// Host tests for src/speechtext.h.  Run:  c++ -std=c++17 -I src test/host/test_speechtext.cpp -o /tmp/test_speechtext && /tmp/test_speechtext
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "speechtext.h"
static int fails = 0;
static void expect(bool ok, const char *what) { if (!ok) { fails++; printf("FAIL: %s\n", what); } }
static void same(const std::string &raw, const char *want, const char *what) {
  std::string got; for (char c : raw) if (c != SPEECH_GAP_MARK && c != SPEECH_PAUSE_MARK) got += c;                    // the letter pause marks are checked on their own
 if (got != want) { fails++; printf("FAIL: %s: got \"%s\", wanted \"%s\"\n", what, got.c_str(), want); } }
int main() {
  same(speakCall("K6ATV-7"), "K 6, A T V, dash 7", "a call sign is spelled, with its SSID and the dash");
  same(speakCall("k6atv"), "K 6, A T V", "lower case is said as capitals");
  same(speakCall("N0CALL-"), "N 0, C A L L", "a dash at the end is not said");
  same(speakCall("N0DEMO-11"), "N 0, D E M O, dash 11", "the number after the dash as a number");
  same(speakCall("W6MRA"), "W 6, M R A", "groups");
  same(speakCall("N6AZ-B"), "N 6, A Z, dash B", "a letter after the dash");
  same(speakCall("2E0AB"), "2 E 0, A B", "split after the last digit");
  same(speakCall("WIDE"), "W I D E", "no digit: one group");
  same(speakCall(""), "", "nothing for no call sign");
  same(speakCall(nullptr), "", "nothing for a null call sign");
  same(speakText("Hi :) see you at 10:30"), "Hi smile see you at 10:30", "an emoticon by name; a time is not an emoticon");
  same(speakText("  lots   of   space  "), "lots of space", "spaces made one, none at the ends");
  same(speakText("tab\there\x01\x7f"), "tab here", "control characters become spaces");
  same(speakText("caf\xc3\xa9"), "caf", "non-ASCII is dropped");
  same(speakText("<3"), "heart", "an emoticon alone");
  same(speakMessage("K6ATV-7", "QSL 73"), "Message from K 6, A T V, dash 7. QSL 73", "who from, then the message");
  same(speakMessage("K6ATV", ""), "Message from K 6, A T V.", "an empty message: only who from");

  same(speakLimit("aaaaaaaaaa !!!!!!"), "aaa !!!", "a long run of one character is said three times");
  { std::string l; for (int i = 0; i < 30; i++) l += "1234567 "; std::string r = speakLimit(speakText(l)); expect(r.size() <= SPEECH_MAX_CHARS + 10 && r.find(", and more") == r.size() - 10, "a long message is cut, and says so"); }
  { std::string r = speakLimit(std::string(60, 'x') + std::string(200, 'y')); expect(r.size() < 20, "repeats are squeezed first"); }
  { std::string l; for (int i = 0; i < 120; i++) l += (char)('a' + i % 26); expect(speakLimit(l).size() == SPEECH_MAX_CHARS + 10, "text with no space is cut at the limit"); }
  expect(speakMessage("K6ATV", std::string("</3 </3 </3 </3 </3 </3 </3 </3 </3 </3 </3 </3 </3 </3 </3 </3")).size() < 160, "the limit applies after emoticon names");
  // pauses between the letters of a call sign
  { std::string m = speakMarked(speakCall("K6A").c_str(), 120); expect(m == "<speed level=\"100\">K <break time=\"120ms\"/> 6, A</speed>", "a pause between the letters of a group");
    expect(speakMarked(speakCall("K6A").c_str(), 0) == "<speed level=\"100\">K 6, A</speed>", "none when set to 0");
    expect(speakText("a\x1f""b") == "a b", "a message cannot carry the mark"); }
  // a longer pause between who it is from and what it says
  { std::string m = speakMarked(speakMessage("N0A", "hi").c_str(), 0, 700); expect(m == "<speed level=\"100\">Message from N 0, A. <break time=\"700ms\"/> hi</speed>", "a pause after the sender");
    expect(speakMarked(speakMessage("N0A", "").c_str(), 0, 700).find("<break") == std::string::npos, "none when there is no text");
    expect(speakText("a\x1e""b") == "a b", "a message cannot carry that mark either"); }
  { std::string h, t; expect(speechSplit(speakMessage("N0A", "hi").c_str(), h, t) && h.find("Message from") == 0 && h.back() == '.' && t == " hi", "cut at the pause after the sender");
    expect(!speechSplit(speakMessage("N0A", "").c_str(), h, t) && t.empty() && !h.empty(), "no text: not cut");
    expect(!speechSplit("plain words", h, t) && h == "plain words", "no mark: not cut");
    expect(!speechSplit(nullptr, h, t) && h.empty(), "nothing in, nothing out"); }
  // the fixed gain used while playing as it is made
  { int16_t in[5] = {0, 23000, -11500, 32767, -32768}, o[5]; speechScale(in, 5, 12000, o);
    expect(o[0] == 0 && o[1] == 16800 && o[2] == -8400, "the engine's usual peak is played at the speech peak"); expect(o[3] == 16800 && o[4] == -16800, "anything higher is held there"); }
  // no commands to the synthesiser from a message
  same(speakText("a <play file=x> b"), "a play file=x b", "angle brackets are removed");
  same(speakMarked("x <break/> y"), "<speed level=\"100\">x  break/  y</speed>", "only our own mark is left");
  // loudness
  { std::vector<int16_t> in(100, 0), out; in[3] = 6000; in[7] = -3000; speechLevel(in.data(), in.size(), 12000, out); expect(out.size() == 100 && out[3] == 16800 && out[7] == -8400, "brought to the peak, a little higher than the other sounds"); }
  { std::vector<int16_t> in(100, 0), out; in[0] = 100; speechLevel(in.data(), in.size(), 12000, out); expect(out[0] == 400, "at most 4 times louder"); }
  { std::vector<int16_t> in(100, 0), out; in[0] = 20000; speechLevel(in.data(), in.size(), 30000, out); expect(out[0] == 32000, "never past what the samples can hold"); }
  { std::vector<int16_t> out; speechLevel(nullptr, 0, 12000, out); expect(out.empty(), "nothing in, nothing out"); }
  printf(fails ? "%d FAILED\n" : "all passed\n", fails);
  return fails != 0;
}
