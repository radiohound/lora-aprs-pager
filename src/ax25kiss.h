// BLE TNC (KISS over Bluetooth LE): the conversion between a LoRa APRS packet (text "SRC>DST,PATH:info") and the AX.25 UI frame that phone apps
// (the aprs.fi app, PocketPacket...) exchange as KISS, the KISS framing itself, and the rules for what a phone may have transmitted.
// Plain C++ with no hardware, tested on a PC in test/host/test_ax25kiss.cpp. The standard: github.com/hessu/aprs-specs BLE-KISS-API.md.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <ctype.h>
#include <strings.h>

namespace ax {

// ---- TNC2 text <-> AX.25 UI frame --------------------------------------------------------------------------------------------------------------------
// AX.25 UI frame: destination (7 bytes), source (7), up to 8 digipeaters (7 each), control 03, PID F0, then the information field. An address is its six
// letters/digits shifted left one bit (padded with spaces) and an SSID byte: C/H bit 0x80, reserved 0x60, SSID << 1, and 0x01 on the last address.
constexpr int MAX_DIGIS = 8;
constexpr size_t MAX_INFO = 255;

// "K6ATV-10" or "WIDE2-1*" -> 7 address bytes. `star` is set if the name ends in '*' (digipeater that has used it). False if it is not a valid address.
inline bool encodeAddr(const char *s, size_t n, uint8_t *out, bool &star) {
  star = false; if (n && s[n - 1] == '*') { star = true; n--; }
  size_t base = n; int ssid = 0;
  for (size_t i = 0; i < n; i++) if (s[i] == '-') { base = i; break; }
  if (base == 0 || base > 6) return false;
  if (base < n) {                                                   // an SSID: one or two digits, 0 to 15
    const size_t sl = n - base - 1; if (sl < 1 || sl > 2) return false;
    for (size_t i = base + 1; i < n; i++) { if (s[i] < '0' || s[i] > '9') return false; ssid = ssid * 10 + (s[i] - '0'); }
    if (ssid > 15) return false;
  }
  for (size_t i = 0; i < 6; i++) {
    char c = i < base ? s[i] : ' ';
    if (c >= 'a' && c <= 'z') c -= 32;
    if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ')) return false;
    out[i] = (uint8_t)(c << 1);
  }
  out[6] = (uint8_t)(0x60 | (ssid << 1));
  return true;
}

inline size_t decodeAddr(const uint8_t *a, char *out /* >= 10 */) {   // "K6ATV-10"; returns the length
  size_t n = 0; for (int i = 0; i < 6; i++) { char c = (char)(a[i] >> 1); if (c != ' ') out[n++] = c; }
  const int ssid = (a[6] >> 1) & 0x0F; if (ssid) { out[n++] = '-'; if (ssid >= 10) out[n++] = '1'; out[n++] = (char)('0' + ssid % 10); }
  out[n] = 0; return n;
}

// "SRC>DST,DIGI1*,DIGI2:info" -> frame. Returns the length, or 0 if the text is not a packet we can express (too many digipeaters, bad call sign...).
inline size_t tnc2ToAx25(const char *t, size_t n, uint8_t *out, size_t cap) {
  size_t colon = n; for (size_t i = 0; i < n; i++) if (t[i] == ':') { colon = i; break; }
  if (colon >= n) return 0;
  size_t gt = colon; for (size_t i = 0; i < colon; i++) if (t[i] == '>') { gt = i; break; }
  if (gt == 0 || gt >= colon) return 0;
  const size_t info = n - colon - 1; if (info > MAX_INFO) return 0;
  const char *names[1 + MAX_DIGIS]; size_t lens[1 + MAX_DIGIS]; int cnt = 0;       // the destination, then the digipeaters
  const char *src = t; const size_t srcN = gt;
  size_t start = gt + 1;
  for (size_t i = gt + 1; i <= colon; i++) if (i == colon || t[i] == ',') {
    if (i == start || cnt >= 1 + MAX_DIGIS) return 0;               // an empty name, or too many digipeaters
    names[cnt] = t + start; lens[cnt] = i - start; cnt++; start = i + 1;
  }
  const size_t need = 14 + (size_t)(cnt - 1) * 7 + 2 + info; if (need > cap) return 0;
  uint8_t *p = out; bool star;
  if (!encodeAddr(names[0], lens[0], p, star) || star) return 0; p[6] |= 0x80; p += 7;      // destination: C bit set
  if (!encodeAddr(src, srcN, p, star) || star) return 0; p += 7;                            // source
  for (int d = 1; d < cnt; d++) { if (!encodeAddr(names[d], lens[d], p, star)) return 0; if (star) p[6] |= 0x80; p += 7; }
  p[-1] |= 0x01;                                                    // the last address ends the address field
  *p++ = 0x03; *p++ = 0xF0; memcpy(p, t + colon + 1, info); p += info;
  return (size_t)(p - out);
}

// frame -> "SRC>DST,DIGI1*,DIGI2:info". Returns the length (text is not NUL terminated), or 0 if it is not a UI frame with PID F0 we understand.
inline size_t ax25ToTnc2(const uint8_t *f, size_t n, char *out, size_t cap) {
  if (n < 16) return 0;
  size_t addrs = 0; while (addrs < 2 + MAX_DIGIS && (addrs + 1) * 7 <= n) { addrs++; if (f[addrs * 7 - 1] & 0x01) break; }
  if (!(f[addrs * 7 - 1] & 0x01) || addrs < 2) return 0;
  const size_t at = addrs * 7; if (at + 2 > n || f[at] != 0x03 || f[at + 1] != 0xF0) return 0;      // UI frame, no layer 3
  char d[12], s[12]; decodeAddr(f, d); decodeAddr(f + 7, s);
  size_t o = 0; auto put = [&](const char *x, size_t l) { if (o + l > cap) return false; memcpy(out + o, x, l); o += l; return true; };
  if (!put(s, strlen(s)) || !put(">", 1) || !put(d, strlen(d))) return 0;
  for (size_t a = 2; a < addrs; a++) { char c[12]; size_t l = decodeAddr(f + a * 7, c); if (!put(",", 1) || !put(c, l)) return 0; if ((f[a * 7 + 6] & 0x80) && !put("*", 1)) return 0; }
  if (!put(":", 1)) return 0; const size_t info = n - at - 2; if (!put((const char *)f + at + 2, info)) return 0;
  return o;
}

// ---- KISS framing -------------------------------------------------------------------------------------------------------------------------------------
constexpr uint8_t FEND = 0xC0, FESC = 0xDB, TFEND = 0xDC, TFESC = 0xDD;

// One data frame for port 0: FEND, command byte 00, the data with FEND/FESC escaped, FEND. Returns the length, or 0 if it does not fit.
inline size_t kissEncode(const uint8_t *d, size_t n, uint8_t *out, size_t cap) {
  size_t o = 0; if (cap < 3) return 0;
  out[o++] = FEND; out[o++] = 0x00;
  for (size_t i = 0; i < n; i++) {
    if (d[i] == FEND || d[i] == FESC) { if (o + 2 > cap - 1) return 0; out[o++] = FESC; out[o++] = d[i] == FEND ? TFEND : TFESC; }
    else { if (o + 1 > cap - 1) return 0; out[o++] = d[i]; }
  }
  out[o++] = FEND; return o;
}

// Takes the bytes as they arrive (a frame may span several BLE writes, or one write may hold several frames) and hands over each complete frame.
class KissDecoder {
 public:
  static constexpr size_t CAP = 700;               // 2 * 329 + 2 would be the longest AX.25 frame all escaped; ours are at most about 300
  // cb(command byte, data, length) for each frame; the command byte's low nibble is the command (0 = data), its high nibble the port.
  template <typename CB> void feed(const uint8_t *b, size_t n, CB cb) {
    for (size_t i = 0; i < n; i++) {
      const uint8_t c = b[i];
      if (c == FEND) { if (inFrame_ && len_ > 0 && !over_) cb(cmd_, buf_, len_); inFrame_ = true; first_ = true; len_ = 0; over_ = false; esc_ = false; continue; }
      if (!inFrame_) continue;                     // bytes before the first FEND
      uint8_t v = c;
      if (esc_) { esc_ = false; v = c == TFEND ? FEND : c == TFESC ? FESC : c; }
      else if (c == FESC) { esc_ = true; continue; }
      if (first_) { cmd_ = v; first_ = false; continue; }
      if (len_ < CAP) buf_[len_++] = v; else over_ = true;
    }
  }
  void reset() { inFrame_ = false; len_ = 0; over_ = false; esc_ = false; }
 private:
  uint8_t buf_[CAP]; size_t len_ = 0; uint8_t cmd_ = 0; bool inFrame_ = false, first_ = false, over_ = false, esc_ = false;
};

// ---- What a phone may have transmitted ---------------------------------------------------------------------------------------------------------------
enum PhoneTx : int { TX_OFF = 0, TX_MESSAGES = 1, TX_ANY = 2, TX_IGATE = 3 };     // iGate: any packet, and messages passed on from the internet
enum Verdict : int { V_OK = 0, V_OFF, V_NOT_PACKET, V_NO_CALL, V_NOT_MY_CALL, V_NOT_MESSAGE, V_THIRD_PARTY, V_INTERNET_PATH, V_TOO_LONG, V_COUNT };
inline const char *verdictText(Verdict v) {
  static const char *const T[V_COUNT] = {"ok", "the phone may not transmit", "not a packet we can send", "no call sign saved", "source is not my call sign", "only messages are allowed",
    "third-party packets stay off the air", "internet path stays off the air", "too long"};
  return v >= 0 && v < V_COUNT ? T[v] : "";
}
inline bool sameBase(const char *a, size_t an, const char *b) {            // K6ATV-6 and K6ATV-14 are the same call sign
  size_t ab = an; for (size_t i = 0; i < an; i++) if (a[i] == '-') { ab = i; break; }
  size_t bn = strlen(b), bb = bn; for (size_t i = 0; i < bn; i++) if (b[i] == '-') { bb = i; break; }
  if (ab != bb) return false;
  for (size_t i = 0; i < ab; i++) if (toupper((unsigned char)a[i]) != toupper((unsigned char)b[i])) return false;
  return true;
}
// A message an iGate passes on from the internet, as the information field: }SENDER>DEST,TCPIP,MYCALL*::ADDRESSEE:text. Only a message
// (nothing else from the internet goes on the air), marked TCPIP and with this station as the gate, so that no other station gates it back.
inline bool gatedMessage(const char *info, size_t n, const char *myCall) {
  if (n < 2 || info[0] != '}') return false;
  size_t colon = n; for (size_t i = 1; i < n; i++) if (info[i] == ':') { colon = i; break; }
  size_t gt = colon; for (size_t i = 1; i < colon; i++) if (info[i] == '>') { gt = i; break; }
  if (colon >= n || gt <= 1 || gt >= colon) return false;
  if (!(colon + 11 < n && info[colon + 1] == ':' && info[colon + 11] == ':')) return false;           // the addressee, 9 characters
  bool tcpip = false, mine = false;
  for (size_t i = gt + 1; i < colon;) {
    size_t j = i; while (j < colon && info[j] != ',') j++;
    size_t l = j - i; const char *h = info + i;
    if (l == 5 && !strncasecmp(h, "TCPIP", 5)) tcpip = true;
    if (l > 1 && h[l - 1] == '*' && sameBase(h, l - 1, myCall)) mine = true;
    i = j + 1;
  }
  return tcpip && mine;
}
// text: the packet as TNC2. myCall: this station's call sign ("N0CALL" = none). OK means it may go on the air as the LoRa frame 3C FF 01 + text.
inline Verdict phoneMayTransmit(PhoneTx mode, const char *myCall, const char *t, size_t n) {
  if (mode == TX_OFF) return V_OFF;
  if (!strcmp(myCall, "N0CALL") || !*myCall) return V_NO_CALL;
  size_t colon = n; for (size_t i = 0; i < n; i++) if (t[i] == ':') { colon = i; break; }
  size_t gt = colon; for (size_t i = 0; i < colon; i++) if (t[i] == '>') { gt = i; break; }
  if (colon >= n || gt == 0 || gt >= colon) return V_NOT_PACKET;
  if (!sameBase(t, gt, myCall)) return V_NOT_MY_CALL;
  if (n + 3 > 255) return V_TOO_LONG;
  const char *info = t + colon + 1; const size_t in = n - colon - 1;
  if (in && info[0] == '}' && !(mode == TX_IGATE && gatedMessage(info, in, myCall))) return V_THIRD_PARTY;
  // the path: nothing from the internet side (TCPIP, TCPXX, q constructs, IGATE...) goes out on RF
  for (size_t i = gt + 1; i < colon;) {
    size_t j = i; while (j < colon && t[j] != ',') j++;
    const size_t l = j - i; const char *h = t + i;
    if ((l >= 5 && !strncasecmp(h, "TCPIP", 5)) || (l >= 5 && !strncasecmp(h, "TCPXX", 5)) || (l >= 2 && (h[0] == 'q' || h[0] == 'Q') && h[1] == 'A') ||
        (l >= 5 && !strncasecmp(h, "IGATE", 5))) return V_INTERNET_PATH;
    i = j + 1;
  }
  if (mode == TX_MESSAGES) { if (!(in && info[0] == ':')) return V_NOT_MESSAGE; }
  return V_OK;
}

}  // namespace ax
