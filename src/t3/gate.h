// The iGate's rules, as the Pi's (lora-aprs-pi, igate.py): what goes from RF to APRS-IS, and which messages may come back. Plain C++.
#pragma once
#include <string>
#include <stdint.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>

namespace gate {

// The APRS-IS passcode, worked out from the call sign (the SSID is not part of it). The widely published hash, not a secret.
inline int passcode(const char *call) {
  int h = 0x73E2, i = 0;
  for (const char *c = call; *c && *c != '-'; c++, i++) h ^= toupper((unsigned char)*c) << (i % 2 == 0 ? 8 : 0);
  return h & 0x7FFF;
}

struct Split { std::string src, dest, path, info; };
inline bool split(const std::string &t, Split &o) {
  const size_t colon = t.find(':'), gt = t.find('>');
  if (colon == std::string::npos || gt == std::string::npos || gt == 0 || gt > 9 || gt > colon) return false;
  size_t comma = t.find(',', gt); if (comma == std::string::npos || comma > colon) comma = colon;
  o.src = t.substr(0, gt); o.dest = t.substr(gt + 1, comma - gt - 1);
  o.path = comma < colon ? t.substr(comma + 1, colon - comma - 1) : ""; o.info = t.substr(colon + 1);
  auto call = [](const std::string &c) { if (c.empty() || c.size() > 9) return false; for (char x : c) if (!isalnum((unsigned char)x) && x != '-') return false; return true; };
  return call(o.src) && call(o.dest);
}
// A hop that keeps a packet off APRS-IS (or, from APRS-IS, off the air), with or without the used mark.
inline bool blocked(const std::string &path, bool fromIs = false) {      // fromIs: TCPIP is on every packet there
  for (size_t at = 0; at < path.size();) {
    size_t end = path.find(',', at); if (end == std::string::npos) end = path.size();
    std::string h = path.substr(at, end - at); at = end + 1;
    while (!h.empty() && h.back() == '*') h.pop_back();
    if ((!fromIs && !strcasecmp(h.c_str(), "TCPIP")) || !strcasecmp(h.c_str(), "TCPXX") || !strcasecmp(h.c_str(), "RFONLY") || !strcasecmp(h.c_str(), "NOGATE")) return true;
  }
  return false;
}
// The APRS-IS line (without its line end) for a packet heard on RF, or false if it is not to be passed on.
inline bool toIs(const char *text, size_t n, const char *me, std::string &line) {
  std::string t(text, n);
  const size_t end = t.find_first_of("\r\n"); if (end != std::string::npos) t.resize(end);      // never a second line onto APRS-IS
  Split s; if (!split(t, s) || blocked(s.path)) return false;
  if (!s.info.empty() && s.info[0] == '}') {                                                    // third party: judge the packet inside
    t = s.info.substr(1); if (!split(t, s) || blocked(s.path)) return false;
  }
  if (!s.info.empty() && s.info[0] == '?') return false;
  if (!strcasecmp(s.src.c_str(), me)) return false;
  const size_t colon = t.find(':');
  line = t.substr(0, colon) + ",qAO," + me + t.substr(colon);
  return true;
}

// Stations heard on RF lately: only a message for one of them comes back from the internet.
class Heard {
 public:
  static constexpr uint32_t KEEP_MS = 30UL * 60 * 1000;
  void note(const std::string &call, uint32_t now) {
    Ent *b = &e_[0];
    for (auto &e : e_) { if (!strcasecmp(e.call, call.c_str())) { b = &e; break; } if (!e.call[0] || (b->call[0] && now - e.at > now - b->at)) b = &e; }
    strncpy(b->call, call.c_str(), sizeof b->call - 1); b->call[sizeof b->call - 1] = 0; b->at = now;
  }
  bool lately(const std::string &call, uint32_t now) const {
    for (const auto &e : e_) if (e.call[0] && !strcasecmp(e.call, call.c_str())) return now - e.at < KEEP_MS;
    return false;
  }
 private:
  struct Ent { char call[10] = ""; uint32_t at = 0; } e_[48];
};

// A line from APRS-IS: the packet to send on the air (third-party form), or false. Only messages (their acks too) for a
// station heard here, from a station that was not heard here itself.
inline bool toRf(const std::string &line, const char *me, const char *tocall, const Heard &heard, uint32_t now, std::string &out) {
  Split s; if (line.empty() || line[0] == '#' || !split(line, s) || blocked(s.path, true)) return false;
  const std::string &i = s.info;
  if (i.size() < 11 || i[0] != ':' || i[10] != ':') return false;
  std::string to = i.substr(1, 9); while (!to.empty() && to.back() == ' ') to.pop_back();
  if (to.empty() || !strcasecmp(to.c_str(), me) || !strcasecmp(s.src.c_str(), me)) return false;
  if (!heard.lately(to, now) || heard.lately(s.src, now)) return false;
  out = std::string(me) + ">" + tocall + ":}" + s.src + ">" + s.dest + ",TCPIP," + me + "*:" + i;
  return out.size() + 3 <= 255;
}

}  // namespace gate
