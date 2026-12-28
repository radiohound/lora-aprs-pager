// Digipeater: decides whether to repeat a plain LoRa APRS packet, when, and builds the repeated frame. Plain C++ with no hardware, tested on a PC in
// test/host/test_digipeat.cpp. The rules are those of the Pi digipeater (lora_aprs_pi/digi.py and station.py); only standard frames (3C FF 01 + text) are
// repeated, never LACF.
//
//   fill-in  repeats WIDE1-1, and any packet addressed to this station's call sign through its path
//   wide     also repeats WIDE2-1 and WIDE2-2
//
// The first hop not yet used decides: WIDE1-1 -> MYCALL*, WIDE2-1 -> MYCALL*, WIDE2-2 -> MYCALL*,WIDE2-1, MYCALL -> MYCALL*. A path that breaks the
// WIDEn-N rule (1 <= N <= n <= 7) is never repeated. NOGATE and RFONLY mean "keep it on RF", which is what a digipeater does.
//
// A repeat is queued 3.5 s after the packet was heard (plus 0 to 0.5 s at random) and cancelled if another station repeats it first. The same
// packet (source, destination and content, not the path) is not repeated twice within 30 s. The option "moving stations only" repeats a position
// only from a station that has moved since the last position we kept for it (a station heard for the first time counts as moved); packets without
// a position (messages, acknowledgements, status) are always repeated.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <strings.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

namespace dg {

enum Mode : int { OFF = 0, FILL_IN = 1, WIDE = 2 };

enum Why : int {
  OK = 0, W_OFF, W_NOT_PLAIN, W_NOT_APRS, W_OWN, W_BAD_SENDER, W_PATH_RULE, W_ALREADY_US, W_NO_HOPS, W_NOT_SERVED, W_TOO_LONG,
  W_DUPLICATE, W_NOT_MOVED, W_QUEUE_FULL, W_RATE, W_BUSY, W_COUNT
};
inline const char *whyText(Why w) {
  static const char *const T[W_COUNT] = {"repeated", "digipeater off", "not a plain frame", "not an APRS packet", "our own packet", "sender is not a valid call sign",
    "path breaks the WIDEn-N rule", "already repeated by this station", "no hops left", "not a hop this digipeater serves", "path too long",
    "heard already in the last 30 s", "station has not moved", "queue full", "too many repeats in a minute", "channel stayed busy"};
  return w >= 0 && w < W_COUNT ? T[w] : "";
}

constexpr uint32_t WAIT_MS = 3500;          // after the packet was heard
constexpr uint32_t JITTER_MS = 500;         // plus 0 to this at random
constexpr uint32_t DEDUPE_MS = 30000;
constexpr int MAX_HOPS = 8;
constexpr int MAX_PER_MINUTE = 8;
constexpr int BUSY_TRIES = 5;               // the channel was busy this many times: give the repeat up

// ---- call sign test: the iGate firmware's (Utils::callsignIsValid), the same rules as the Pi's digi.py
inline bool callsignValid(const char *call) {
  if (!strcmp(call, "WLNK-1")) return true;
  const int total = (int)strlen(call);
  if (total < 4) return false;
  const char *h = strchr(call, '-'); const int hyphen = h ? (int)(h - call) : -1;
  const int base = hyphen > 0 ? hyphen : total;
  if (hyphen > 0) {                                                 // SSID: one or two digits, not starting with 0
    if (hyphen < 4) return false;
    const char *ssid = call + hyphen + 1; const int sl = (int)strlen(ssid);
    if (sl == 0 || sl > 2 || strchr(ssid, '-')) return false;
    if (sl == 2 && ssid[0] == '0') return false;
    for (int i = 0; i < sl; i++) if (ssid[i] < '0' || ssid[i] > '9') return false;
  }
  if (base < 4 || base > 6) return false;
  auto alpha = [](char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); };
  auto digit = [](char c) { return c >= '0' && c <= '9'; };
  const bool padded = base == 4 && alpha(call[0]) && digit(call[1]) && alpha(call[2]) && alpha(call[3]);      // A0AA is read as _A0AA
  const char c0 = padded ? ' ' : call[0], c1 = padded ? call[0] : call[1], c2 = padded ? call[1] : call[2], c3 = padded ? call[2] : call[3];
  if (!digit(c2) || !alpha(c3)) { if (c0 != 'R' && !digit(c1) && !alpha(c2)) return false; }
  const bool ok = ((alpha(c0) || digit(c0) || c0 == ' ') && alpha(c1)) || (alpha(c0) && digit(c1)) ||
                  (c0 == 'R' && base == 6 && digit(c1) && alpha(c2) && alpha(c3) && alpha(call[4]));
  if (!ok) return false;
  for (int i = 4; i < base; i++) if (!alpha(call[i])) return false;
  return true;
}

// ---- path
struct Hops { char h[16][16]; int n; };

inline void upperCopy(char *d, const char *s, size_t cap) { size_t i = 0; for (; s[i] && i + 1 < cap; i++) d[i] = (s[i] >= 'a' && s[i] <= 'z') ? s[i] - 32 : s[i]; d[i] = 0; }
inline bool splitPath(const char *path, size_t pn, Hops &out) {         // false: more than 16 entries, or one too long
  out.n = 0; size_t i = 0;
  while (i <= pn) {
    size_t j = i; while (j < pn && path[j] != ',') j++;
    if (j > i) { if (out.n >= 16 || j - i >= sizeof out.h[0]) return false; memcpy(out.h[out.n], path + i, j - i); out.h[out.n][j - i] = 0; out.n++; }
    i = j + 1;
  }
  return true;
}
inline void stripStars(char *s) { size_t n = strlen(s); while (n && s[n - 1] == '*') s[--n] = 0; }
inline bool hasStar(const char *s) { size_t n = strlen(s); return n && s[n - 1] == '*'; }

// the WIDEn-N rule for every WIDE entry (used or not): 1 <= N <= n <= 7
inline bool wideOk(const Hops &p) {
  for (int i = 0; i < p.n; i++) {
    char t[16]; strcpy(t, p.h[i]); stripStars(t);
    if (strlen(t) >= 7 && !strncmp(t, "WIDE", 4) && t[4] >= '0' && t[4] <= '9' && t[5] == '-') {
      bool digits = true; for (const char *c = t + 6; *c; c++) if (*c < '0' || *c > '9') digits = false;
      if (!digits) continue;
      const int n = t[4] - '0', N = atoi(t + 6);
      if (!(N >= 1 && N <= n && n <= 7)) return false;
    }
  }
  return true;
}

// How many digipeaters have already used this path: everything up to the last entry marked *. Some mark every used entry, some only the last one.
inline int usedHops(const char *path, size_t pn) { Hops p; if (!splitPath(path, pn, p)) return 99; int u = 0; for (int i = 0; i < p.n; i++) if (hasStar(p.h[i])) u = i + 1; return u; }

// The path to repeat with: OK and out filled, or the reason.
inline Why newPath(const char *path, size_t pn, const char *mycall, Mode mode, char *out, size_t cap) {
  if (mode != FILL_IN && mode != WIDE) return W_OFF;
  Hops p; if (!splitPath(path, pn, p)) return W_TOO_LONG;
  if (!wideOk(p)) return W_PATH_RULE;
  int used = -1; for (int i = 0; i < p.n; i++) if (hasStar(p.h[i])) used = i;
  for (int i = 0; i <= used; i++) { char t[16]; upperCopy(t, p.h[i], sizeof t); stripStars(t); if (!strcmp(t, mycall)) return W_ALREADY_US; }
  const int k = used + 1;
  if (k >= p.n) return W_NO_HOPS;
  char hop[16]; upperCopy(hop, p.h[k], sizeof hop);
  char mine[16]; snprintf(mine, sizeof mine, "%s*", mycall);
  const char *repl[2] = {nullptr, nullptr}; int nr = 0;
  if (!strcmp(hop, mycall) || !strcmp(hop, "WIDE1-1")) repl[nr++] = mine;
  else if (mode == WIDE && !strcmp(hop, "WIDE2-1")) repl[nr++] = mine;
  else if (mode == WIDE && !strcmp(hop, "WIDE2-2")) { repl[nr++] = mine; repl[nr++] = "WIDE2-1"; }
  else return W_NOT_SERVED;
  const char *o[20]; int no = 0;
  for (int i = 0; i < k; i++) o[no++] = p.h[i];
  for (int i = 0; i < nr; i++) o[no++] = repl[i];
  for (int i = k + 1; i < p.n; i++) o[no++] = p.h[i];
  if (no > MAX_HOPS) return W_TOO_LONG;
  size_t len = 0; out[0] = 0;
  for (int i = 0; i < no; i++) {
    const size_t l = strlen(o[i]);
    if (len + l + 2 > cap) return W_TOO_LONG;
    if (i) out[len++] = ',';
    memcpy(out + len, o[i], l); len += l; out[len] = 0;
  }
  return OK;
}

// A TNC2 text split in place into its parts (pointers into the text, lengths).
struct Parts { const char *src; size_t srcN; const char *dest; size_t destN; const char *path; size_t pathN; const char *info; size_t infoN; };
inline bool split(const char *t, size_t n, Parts &p) {
  size_t colon = n; for (size_t i = 0; i < n; i++) if (t[i] == ':') { colon = i; break; }
  if (colon >= n) return false;
  size_t gt = colon; for (size_t i = 0; i < colon; i++) if (t[i] == '>') { gt = i; break; }
  if (gt >= colon || gt == 0) return false;
  size_t comma = colon; for (size_t i = gt + 1; i < colon; i++) if (t[i] == ',') { comma = i; break; }
  p.src = t; p.srcN = gt; p.dest = t + gt + 1; p.destN = comma - gt - 1;
  p.path = comma < colon ? t + comma + 1 : t + colon; p.pathN = comma < colon ? colon - comma - 1 : 0;
  p.info = t + colon + 1; p.infoN = n - colon - 1;
  return true;
}

// FNV-1a over source, destination and content: the path (and so a repeat of it) is not part of it
inline uint32_t packetKey(const Parts &p) {
  uint32_t h = 2166136261u;
  auto add = [&h](const char *s, size_t n) { for (size_t i = 0; i < n; i++) { h ^= (uint8_t)s[i]; h *= 16777619u; } };
  add(p.src, p.srcN); add("\x01", 1); add(p.dest, p.destN); add("\x02", 1); add(p.info, p.infoN);
  return h ? h : 1;
}

// The repeated packet: TNC2 text into out (SRC>DEST,NEWPATH:INFO), or the reason.
inline Why decide(const char *t, size_t n, const char *mycall, Mode mode, char *out, size_t cap, uint32_t *key = nullptr) {
  Parts p; if (!split(t, n, p)) return W_NOT_APRS;
  char src[12]; if (p.srcN >= sizeof src) return W_BAD_SENDER; memcpy(src, p.src, p.srcN); src[p.srcN] = 0;
  char up[12]; upperCopy(up, src, sizeof up);
  if (!strcmp(up, mycall)) return W_OWN;
  char np[96]; const Why w = newPath(p.path, p.pathN, mycall, mode, np, sizeof np);
  if (w != OK) return w;
  if (!callsignValid(src)) return W_BAD_SENDER;
  const size_t need = p.srcN + 1 + p.destN + 1 + strlen(np) + 1 + p.infoN;
  if (need + 1 > cap || need + 3 > 255) return W_TOO_LONG;
  size_t o = 0;
  memcpy(out + o, p.src, p.srcN); o += p.srcN; out[o++] = '>';
  memcpy(out + o, p.dest, p.destN); o += p.destN; out[o++] = ',';
  memcpy(out + o, np, strlen(np)); o += strlen(np); out[o++] = ':';
  memcpy(out + o, p.info, p.infoN); o += p.infoN; out[o] = 0;
  if (key) *key = packetKey(p);
  return OK;
}

// ---- stations heard recently: where each last was, to tell whether it is moving
inline double metresBetween(double la1, double lo1, double la2, double lo2) {
  const double R = 111195.0, dla = (la2 - la1) * R, dlo = (lo2 - lo1) * R * cos((la1 + la2) * 0.5 * M_PI / 180.0);
  return sqrt(dla * dla + dlo * dlo);
}
class MoveTable {
 public:
  static constexpr int N = 48;
  static constexpr uint32_t KEEP_MS = 2UL * 3600 * 1000;
  // A position heard from `call`: has the station moved at least `metres` since the position we kept for it? A first time counts as moved.
  bool moved(const char *call, double lat, double lon, int metres, uint32_t now) {
    Ent *e = find(call, now);
    if (!e) { e = oldest(); strncpy(e->call, call, sizeof e->call - 1); e->call[sizeof e->call - 1] = 0; e->lat = lat; e->lon = lon; e->at = now; e->used = true; return true; }
    e->at = now;
    if (metresBetween(e->lat, e->lon, lat, lon) >= metres) { e->lat = lat; e->lon = lon; return true; }
    return false;
  }
 private:
  struct Ent { bool used = false; char call[10] = ""; double lat = 0, lon = 0; uint32_t at = 0; } t_[N];
  Ent *find(const char *call, uint32_t now) { for (auto &e : t_) if (e.used && (uint32_t)(now - e.at) < KEEP_MS && !strcasecmp(e.call, call)) return &e; return nullptr; }
  Ent *oldest() { Ent *b = &t_[0]; for (auto &e : t_) { if (!e.used) return &e; if ((int32_t)(b->at - e.at) > 0) b = &e; } return b; }
};

// ---- packets repeated or queued in the last 30 s
class Dedupe {
 public:
  bool isNew(uint32_t key, uint32_t now) {      // true the first time (and records it); false for the same packet within 30 s
    int slot = -1; uint32_t oldest = 0;
    for (int i = 0; i < N; i++) {
      if (k_[i] == key && (uint32_t)(now - t_[i]) < DEDUPE_MS) return false;
      const uint32_t age = k_[i] ? (uint32_t)(now - t_[i]) : 0xFFFFFFFFu;
      if (slot < 0 || age > oldest) { slot = i; oldest = age; }
    }
    k_[slot] = key; t_[slot] = now; return true;
  }
 private:
  static constexpr int N = 32;
  uint32_t k_[N] = {0}, t_[N] = {0};
};

// ---- the digipeater: the queue of repeats waiting, and the counters
struct Job { bool used = false; uint32_t key = 0, due = 0; int usedHops = 0; uint8_t tries = 0; uint16_t len = 0; char text[256];
  // a repeat of a frame that did not arrive as text (LACF): the frame as received and what was measured, or originN = 0
  uint8_t origin[255]; uint8_t originN = 0; float rssi = 0, snr = 0, offsetHz = 0; uint32_t heardAt = 0; };

class Digi {
 public:
  uint32_t repeated = 0, cancelled = 0, skipped = 0, reason[W_COUNT] = {0};
  static constexpr int QN = 4;

  // A packet was received (frame = the bytes as received, 3C FF 01 first). Queues a repeat, or says why not.
  Why consider(const uint8_t *frame, size_t n, const char *mycall, Mode mode, bool movingOnly, int moveMetres, bool hasPos, double lat, double lon,
               uint32_t now, uint16_t rnd) {
    if (mode == OFF) return W_OFF;                                  // off: nothing is counted
    if (n < 4 || frame[0] != 0x3C || frame[1] != 0xFF || frame[2] != 0x01) return count(W_NOT_PLAIN);
    char text[256]; uint32_t key = 0;
    const Why w = decide((const char *)frame + 3, n - 3, mycall, mode, text, sizeof text, &key);
    if (w != OK) return count(w);
    if (movingOnly && hasPos) {
      Parts p; split((const char *)frame + 3, n - 3, p); char src[12]; memcpy(src, p.src, p.srcN); src[p.srcN] = 0;
      if (!moves_.moved(src, lat, lon, moveMetres, now)) return count(W_NOT_MOVED);
    }
    if (!seen_.isNew(key, now)) return count(W_DUPLICATE);
    Job *j = nullptr; for (auto &q : q_) if (!q.used) { j = &q; break; }
    if (!j) return count(W_QUEUE_FULL);
    Parts h; split((const char *)frame + 3, n - 3, h);                // the heard path (not ours) says how many hops were used
    last_ = j; j->originN = 0;
    j->used = true; j->key = key; j->tries = 0; j->usedHops = usedHops(h.path, h.pathN);
    j->due = now + WAIT_MS + (rnd % (JITTER_MS + 1));
    j->text[0] = 0x3C; j->text[1] = (char)0xFF; j->text[2] = 0x01; j->len = (uint16_t)(3 + strlen(text)); memcpy(j->text + 3, text, strlen(text) + 1);
    return OK;
  }

  // Right after consider() answered OK: the frame this repeat came from was not text.
  void keepOrigin(const uint8_t *f, size_t n, float rssi, float snr, float offsetHz, uint32_t now) {
    if (!last_ || !last_->used || n > sizeof last_->origin) return;
    memcpy(last_->origin, f, n); last_->originN = (uint8_t)n; last_->rssi = rssi; last_->snr = snr; last_->offsetHz = offsetHz; last_->heardAt = now;
  }
  void drop(Job *j) { j->used = false; }

  // Any received packet: if it is a repeat (one more hop used) of a packet we have waiting, ours is cancelled.
  void heard(const uint8_t *frame, size_t n) {
    if (n < 4 || frame[0] != 0x3C || frame[1] != 0xFF || frame[2] != 0x01) return;
    Parts p; if (!split((const char *)frame + 3, n - 3, p)) return;
    const uint32_t key = packetKey(p); const int u = usedHops(p.path, p.pathN);
    for (auto &q : q_) if (q.used && q.key == key && u > q.usedHops) { q.used = false; cancelled++; }
  }

  // The repeat that is due now, or null. It stays queued until finish() is called for it.
  Job *due(uint32_t now) {
    for (auto &q : q_) if (q.used && (int32_t)(now - q.due) >= 0) {
      if (sentRecently(now) >= MAX_PER_MINUTE) { q.used = false; count(W_RATE); continue; }
      return &q;
    }
    return nullptr;
  }
  void sent(Job *j, uint32_t now) { j->used = false; repeated++; sends_[si_++ % MAX_PER_MINUTE] = now ? now : 1; }
  void busy(Job *j, uint32_t now, uint16_t rnd) {                    // the channel was not free: try again in a moment, or give up
    if (++j->tries >= BUSY_TRIES) { j->used = false; count(W_BUSY); return; }
    j->due = now + 300 + (rnd % 700);
  }
  int pending() const { int n = 0; for (auto &q : q_) if (q.used) n++; return n; }
  void clear() { for (auto &q : q_) q.used = false; }               // when it is switched off or a call starts

 private:
  Job *last_ = nullptr;
  Job q_[QN]; Dedupe seen_; MoveTable moves_; uint32_t sends_[MAX_PER_MINUTE] = {0}; uint32_t si_ = 0;
  Why count(Why w) { reason[w]++; if (w != OK) skipped++; return w; }
  int sentRecently(uint32_t now) const { int n = 0; for (uint32_t t : sends_) if (t && (uint32_t)(now - t) < 60000) n++; return n; }
};

}  // namespace dg
