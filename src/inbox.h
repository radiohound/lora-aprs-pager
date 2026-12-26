// The radio's messages, shared with a connected phone: one inbox, one set of numbers, one acknowledger. Plain C++, tested in
// test/host/test_inbox.cpp.
//
// KISS command 6 frames (beside blesettings.h). First data byte:
//   phone -> radio:  'I'                      send me your messages, and tell me of changes from now on
//                    'N' ref\tpeer\ttext      send this message
//                    'A' seq                  send that one again
//                    'K' peer\tnumber\t1|0    its ack (1) or rej (0) came over the internet
//                    'O' peer                 read
//                    'D' peer                 delete the conversation
//                    'X' seq                  delete that one; if it was still being sent, stop
//   radio -> phone:  'I' seq\tstate\tflags\tepoch\tnumber\tpeer\ttext     a message, new or changed (flags: 1 mine, 2 read)
//                    'I'                      that was all of them
//                    'N' ref\tseq\twhy        seq 0: not taken, and why
#pragma once
#include <map>
#include <stdlib.h>
#include "messaging.h"

namespace ibx {

inline std::string line(const msg::Msg &x) {
  char head[64];
  snprintf(head, sizeof head, "%u\t%u\t%u\t%u\t%.6s\t%.9s\t", (unsigned)x.seq, (unsigned)x.state, (unsigned)((x.out ? 1 : 0) | (x.read ? 2 : 0)), (unsigned)x.epoch, x.id, x.peer);
  std::string s = head;
  for (const char *c = x.text; *c && c < x.text + sizeof x.text; c++) s += (unsigned char)*c < 32 ? ' ' : *c;
  return s;
}

// What the phone still has to be told. next() gives a line without forgetting it: told() once it is on its way.
class Feed {
public:
  bool on = false;
  void start() { on = true; ended = false; appAcks = false; sent.clear(); }     // an app that asks for the inbox leaves the acking to the radio
  void stop() { on = false; appAcks = false; sent.clear(); }                     // no phone: forgotten
  // The radio acks what is sent to it, until a connected app is seen doing that itself (then there would be two).
  // `t`: a packet the app asks to have sent, "SRC>DST,PATH::ADDRESSEE:ack12".
  void fromApp(const msg::Messenger &M, const char *t, size_t n) {
    const msg::Parsed p = msg::parse(t, n);
    if ((p.kind != msg::K_ACK && p.kind != msg::K_REJ) || msg::upperStr(p.from) != M.myCall()) return;
    for (const msg::Msg &x : M.m) if (!x.out && !strcmp(x.peer, p.to) && !strcmp(x.id, p.id)) appAcks = true;     // only of a message the radio got too
  }
  bool leaveAcks() const { return appAcks && !on; }
  bool next(const msg::Messenger &M, std::string &out) {
    if (!on) return false;
    for (const msg::Msg &x : M.m) {
      if (msg::isVoiceText(x.text)) continue;
      auto it = sent.find(x.seq);
      if (it != sent.end() && it->second == mark(x)) continue;
      out = line(x); seq = x.seq; value = mark(x); end = false; return true;
    }
    if (ended) return false;
    out.clear(); end = true; return true;
  }
  void told() { if (end) ended = true; else sent[seq] = value; }
private:
  static uint32_t mark(const msg::Msg &x) { return 1u + x.state * 4u + (x.read ? 2u : 0u); }
  std::map<uint32_t, uint32_t> sent;
  bool appAcks = false;
  uint32_t seq = 0, value = 0; bool end = false, ended = false;
};

inline bool isCommand(uint8_t c) { return c == 'I' || c == 'N' || c == 'A' || c == 'K' || c == 'O' || c == 'D' || c == 'X'; }

// A frame from the phone. `maySend`: apps may transmit. Returns the answer to 'N' (without its letter), else "".
inline std::string command(msg::Messenger &M, Feed &feed, const uint8_t *p, size_t l, uint32_t now, uint32_t epoch, bool maySend) {
  if (!l) return std::string();
  std::vector<std::string> f(1);
  for (size_t i = 1; i < l; i++) { if (p[i] == '\t') f.emplace_back(); else f.back() += (char)p[i]; }
  if (p[0] == 'I') feed.start();
  else if (p[0] == 'N' && f.size() == 3) {
    const char *err = nullptr; uint32_t seq = 0;
    if (!maySend) err = "Apps may transmit is Nothing";
    else seq = M.send(f[1].c_str(), f[2], now, epoch, &err);
    return f[0] + "\t" + std::to_string(seq) + "\t" + (seq || !err ? "" : err);
  }
  else if (p[0] == 'A' && maySend) M.again((uint32_t)strtoul(f[0].c_str(), nullptr, 10), now);
  else if (p[0] == 'K' && f.size() == 3) M.netAck(f[0].c_str(), f[1].c_str(), f[2] != "1");
  else if (p[0] == 'O') M.markRead(f[0]);
  else if (p[0] == 'D') M.removeConversation(f[0], now);
  else if (p[0] == 'X') M.removeMessage((uint32_t)strtoul(f[0].c_str(), nullptr, 10), now);
  return std::string();
}

}  // namespace ibx
