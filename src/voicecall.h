// LoRa Voice (experimental): the call logic, plain C++ with no hardware, tested in test/host/test_voicecall.cpp.
// One station's side of a one-to-one voice call. Events go in (the user's keys, an APRS message that arrived, acknowledgements, the clock, voice
// traffic) and ACTIONS come out for the application to carry out (send this APRS message, switch the radio to the voice channel, ring, pause APRS).
//
// Timing, tuned on real hardware (the APRS channel at SF12: one message is about 3 s on the air): the caller has DELIVERY_MS for the request to be
// acknowledged, then ANSWER_MS (the callee's ring and the OK's trip back); the callee rings RING_MS; after accepting it waits ACCEPT_MS for the ack.
// The call, as agreed:   A presses V on station B  ->  "VOICE? 433.200 SF7 2400" (an APRS message on the normal channel)
//                        B rings; B accepts       ->  "VOICE OK 433.200 SF7 2400"   (or "VOICE NO", "VOICE NO busy", "VOICE NO off")
//                        both move to the voice channel (APRS paused), hold SPACE to talk, either ends it (a BYE on the voice channel)
//                        both return to the normal channel (APRS resumes). Nobody on the voice channel for 60 s: the same.
// The call's own radio settings are the ones in the request; the one who is called uses them. Call signs are compared as typed, with the SSID.
// Station identification needs nothing here: every voice transmission starts and ends with the call sign (src/voicesession.h).
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ctype.h>
#include <string>
#include <vector>
#include "voicelink.h"

namespace vc {
static const uint32_t DELIVERY_MS = 30000, ANSWER_MS = 28000, RING_MS = 20000, ACCEPT_MS = 14000, CONNECT_MS = 12000, INACTIVE_MS = 60000, FIRST_HEARD_MS = 30000, HOUR_MS = 3600000;
static const int MAX_AUTO_PER_HOUR = 6;

struct Params {
  float mhz = 433.200f; int sf = 7; int rate = 2400;                      // rate: 1600, 2400, 2401 (2400 EC) or 3200 bit/s (1200 is still accepted from an older build)
  bool operator==(const Params &o) const { return fabsf(mhz - o.mhz) < 0.0005f && sf == o.sf && rate == o.rate; }
};
inline bool validParams(const Params &p) { return p.mhz >= 420.0f && p.mhz <= 450.0f && p.sf >= 5 && p.sf <= 12 && (p.rate == 1200 || p.rate == 1600 || p.rate == 2400 || p.rate == vl::RATE_2400EC || p.rate == 3200
#ifdef NEURAL_VOICE
    || p.rate == vl::RATE_NEURAL || p.rate == vl::RATE_NEURAL_EC
#endif
    ) && vl::fitsRealTime(p.sf, p.rate); }
inline std::string paramsText(const Params &p) { char b[48]; snprintf(b, sizeof b, "%.3f SF%d %d", p.mhz, p.sf, p.rate); return b; }
inline std::string requestText(const Params &p) { return "VOICE? " + paramsText(p); }
inline std::string acceptText(const Params &p) { return "VOICE OK " + paramsText(p); }
static const char *DECLINE_TEXT = "VOICE NO", *DECLINE_BUSY = "VOICE NO busy", *DECLINE_OFF = "VOICE NO off", *DECLINE_PARAMS = "VOICE NO params", *CANCEL_TEXT = "VOICE CANCEL";

enum MsgKind { M_NONE, M_REQUEST, M_ACCEPT, M_DECLINE, M_CANCEL };
struct Msg { MsgKind kind = M_NONE; Params p; bool hasParams = false; std::string why; };
// Reads a voice control message; false = it is not one (an ordinary text message). Upper or lower case, extra spaces allowed.
inline bool parseMessage(const char *text, Msg &m) {
  std::vector<std::string> t; std::string cur;
  for (const char *c = text; ; c++) { if (*c == ' ' || *c == 0) { if (!cur.empty()) t.push_back(cur), cur.clear(); if (!*c) break; } else cur += (char)toupper((unsigned char)*c); }
  if (t.empty()) return false;
  auto params = [&](size_t i) { if (t.size() < i + 3) return false; char *e = nullptr; float f = strtof(t[i].c_str(), &e); if (e == t[i].c_str() || *e) return false;
    if (t[i + 1].size() < 3 || t[i + 1][0] != 'S' || t[i + 1][1] != 'F') return false; m.p.mhz = f; m.p.sf = atoi(t[i + 1].c_str() + 2); m.p.rate = atoi(t[i + 2].c_str()); return validParams(m.p); };
  m = Msg();
  if (t[0] == "VOICE?") { m.kind = M_REQUEST; m.hasParams = params(1); return true; }
  if (t[0] != "VOICE" || t.size() < 2) return false;
  if (t[1] == "OK") { m.kind = M_ACCEPT; m.hasParams = params(2); return true; }
  if (t[1] == "NO") { m.kind = M_DECLINE; if (t.size() > 2) { m.why = t[2]; for (auto &ch : m.why) ch = (char)tolower((unsigned char)ch); } return true; }
  if (t[1] == "CANCEL") { m.kind = M_CANCEL; return true; }
  return false;
}

enum State { IDLE, CALLING, RINGING, ACCEPTING, CONNECTING, IN_CALL };
enum Reason { R_NONE, R_DECLINED, R_NO_ANSWER, R_BUSY, R_OFF, R_CANCELLED, R_MISSED, R_PEER_ENDED, R_USER_ENDED, R_INACTIVE, R_FAILED };
inline const char *reasonText(Reason r) {
  switch (r) { case R_DECLINED: return "Declined"; case R_NO_ANSWER: return "No answer"; case R_BUSY: return "Busy"; case R_OFF: return "Voice is off there"; case R_CANCELLED: return "Cancelled";
    case R_MISSED: return "Missed call"; case R_PEER_ENDED: return "Call ended"; case R_USER_ENDED: return "Call ended"; case R_INACTIVE: return "Call ended: quiet for 60 s"; case R_FAILED: return "Call failed"; default: return ""; }
}
enum ActType { A_SEND_MESSAGE, A_SEND_BYE, A_SWITCH_VOICE, A_SWITCH_APRS, A_PAUSE_APRS, A_RESUME_APRS, A_RING, A_STOP_RING };
enum Tag { TAG_NONE, TAG_REQUEST, TAG_ACCEPT, TAG_DECLINE, TAG_CANCEL };      // the application hands the tag back in acked() / sendFailed()
struct Action { ActType type; std::string peer, text; Params params; int tag = TAG_NONE; };

class Call {
public:
  explicit Call(const std::string &myCall) : me(myCall) {}
  void setMe(const std::string &c) { me = c; }
  // ---- settings
  bool enabled = false;                       // "Voice calls" in the menu
  bool autoAccept = false;                    // answer by itself, but only for the call signs in allow (a base station)
  std::vector<std::string> allow;             // "K6ATV" allows every SSID of it; "K6ATV-6" only that one
  // ---- what the screens read
  State state() const { return st; }
  const std::string &peer() const { return peerCall; }
  const Params &params() const { return par; }
  Reason reason() const { return why; }       // why the last call ended or failed
  int secondsLeft(uint32_t now) const {       // the countdown while calling or ringing
    uint32_t total = st == CALLING ? (delivered ? ANSWER_MS : DELIVERY_MS) : st == RINGING ? RING_MS : 0; if (!total) return 0; uint32_t used = now - since; return used >= total ? 0 : (int)((total - used + 999) / 1000);
  }
  std::vector<Action> take() { std::vector<Action> a; a.swap(out); return a; }
  // ---- events
  bool userCall(const std::string &to, const Params &p, uint32_t now) {
    if (!enabled || st != IDLE || to.empty() || to == me || !validParams(p)) return false;
    peerCall = to; par = p; st = CALLING; since = now; delivered = false; why = R_NONE; send(to, requestText(p), TAG_REQUEST); return true;
  }
  void userAccept(uint32_t now) { if (st == RINGING) accept(now); }
  void userDecline() { if (st == RINGING) { stopRing(); send(peerCall, DECLINE_TEXT, TAG_DECLINE); finish(R_DECLINED); } }
  void userEnd(uint32_t now) {
    (void)now;
    if (st == CALLING) { send(peerCall, CANCEL_TEXT, TAG_CANCEL); finish(R_CANCELLED); }
    else if (st == RINGING) userDecline();
    else if (st == ACCEPTING || st == CONNECTING) finish(R_CANCELLED);
    else if (st == IN_CALL) leave(R_USER_ENDED, true);
  }
  // An APRS message addressed to this station arrived. true = it was a voice control message (do not show it as text).
  bool message(const std::string &from, const char *text, uint32_t now) {
    Msg m; if (!parseMessage(text, m)) return false;
    switch (m.kind) {
      case M_REQUEST:
        if (!enabled) { send(from, DECLINE_OFF, TAG_DECLINE); return true; }
        if (!m.hasParams) { send(from, DECLINE_PARAMS, TAG_DECLINE); return true; }
        if (st == IDLE) { peerCall = from; par = m.p; incoming(now); }
        else if (st == RINGING && from == peerCall) { /* the same request again */ }
        else if (st == CALLING && from == peerCall) { if (me > from) { par = m.p; incoming(now); } }          // both called at once: the higher call sign gives way
        else send(from, DECLINE_BUSY, TAG_DECLINE);
        return true;
      case M_ACCEPT:
        if (st == CALLING && from == peerCall) { if (m.hasParams && !(m.p == par)) { send(peerCall, CANCEL_TEXT, TAG_CANCEL); finish(R_FAILED); } else { st = CONNECTING; since = now; } }
        return true;
      case M_DECLINE:
        if (st == CALLING && from == peerCall) finish(m.why == "busy" ? R_BUSY : m.why == "off" ? R_OFF : R_DECLINED);
        return true;
      case M_CANCEL:
        if (st == RINGING && from == peerCall) { stopRing(); finish(R_MISSED); }
        return true;
      default: return true;
    }
  }
  void acked(int tag, uint32_t now) {
    if (st == ACCEPTING && tag == TAG_ACCEPT) enter(now);
    else if (st == CALLING && tag == TAG_REQUEST && !delivered) { delivered = true; since = now; }          // it is ringing there: the answer clock starts now
  }                  // the other side acknowledged our "VOICE OK": go to the voice channel
  void sendFailed(int tag) { if ((st == ACCEPTING && tag == TAG_ACCEPT) || (st == CALLING && tag == TAG_REQUEST)) finish(R_FAILED); }
  void incomingAckSent(uint32_t now) { if (st == CONNECTING) enter(now); }                           // our acknowledgement of their "VOICE OK" has gone out: go
  void voiceActivity(uint32_t now) { if (st == IN_CALL) lastActive = now; }                          // we sent a voice packet
  bool peerHeard() const { return heardPeer; }                                                         // the other station has been heard on the voice channel
  // We have just finished talking (the call's clock stood still meanwhile). The other side's report is still to come: the 30 s to hear anybody start from here, not from the start of the call.
  void talked(uint32_t now) { if (st != IN_CALL) return; lastActive = now; if (!heardPeer) since = now; }
  void voiceHeard(uint32_t now) { if (st == IN_CALL) { lastActive = now; heardPeer = true; } }          // a voice packet from the other station, a report included
  void bye(const std::string &from, uint32_t now) { (void)now; if (st == IN_CALL && from == peerCall) leave(R_PEER_ENDED, false); }
  void tick(uint32_t now) {
    const uint32_t used = now - since;
    switch (st) {
      case CALLING: if (used >= (delivered ? ANSWER_MS : DELIVERY_MS)) { send(peerCall, CANCEL_TEXT, TAG_CANCEL); finish(R_NO_ANSWER); } break;
      case RINGING: if (used >= RING_MS) { stopRing(); finish(R_MISSED); } break;
      case ACCEPTING: if (used >= ACCEPT_MS) { enter(now); blind = true; } break;          // no ack of our OK: it may be lost, with the caller already on the voice channel: go there and listen for its hello
      case CONNECTING: if (used >= CONNECT_MS) enter(now); break;
      case IN_CALL:
        if (!heardPeer && now - since >= (blind ? CONNECT_MS : FIRST_HEARD_MS)) leave(R_FAILED, true);              // nobody ever answered on the voice channel (an acknowledgement was lost)
        else if (now - lastActive >= INACTIVE_MS) leave(R_INACTIVE, true);
        break;
      default: break;
    }
  }
private:
  std::string me, peerCall; Params par; State st = IDLE; Reason why = R_NONE; uint32_t since = 0, lastActive = 0; bool heardPeer = false, delivered = false, blind = false; std::vector<Action> out; std::vector<uint32_t> autoAt;
  void push(ActType t, const std::string &peer = "", const std::string &text = "", int tag = TAG_NONE) { Action a; a.type = t; a.peer = peer; a.text = text; a.params = par; a.tag = tag; out.push_back(a); }
  void send(const std::string &to, const std::string &text, int tag) { push(A_SEND_MESSAGE, to, text, tag); }
  void stopRing() { push(A_STOP_RING); }
  void finish(Reason r) { st = IDLE; why = r; }
  static std::string base(const std::string &c) { size_t d = c.find('-'); return d == std::string::npos ? c : c.substr(0, d); }
  static bool same(const std::string &a, const std::string &b) { if (a.size() != b.size()) return false; for (size_t i = 0; i < a.size(); i++) if (toupper((unsigned char)a[i]) != toupper((unsigned char)b[i])) return false; return true; }
  bool allowed(const std::string &from) const { for (auto &e : allow) if (same(e, from) || (e.find('-') == std::string::npos && same(e, base(from)))) return true; return false; }
  bool autoOk(uint32_t now) {                 // auto-accept is on, the caller is on the list, and not more than MAX_AUTO_PER_HOUR in an hour
    if (!autoAccept || !allowed(peerCall)) return false;
    std::vector<uint32_t> keep; for (uint32_t t : autoAt) if (now - t < HOUR_MS) keep.push_back(t); autoAt.swap(keep);
    if ((int)autoAt.size() >= MAX_AUTO_PER_HOUR) return false; autoAt.push_back(now); return true;
  }
  void incoming(uint32_t now) { since = now; why = R_NONE; if (autoOk(now)) accept(now); else { st = RINGING; push(A_RING, peerCall); } }
  void accept(uint32_t now) { if (st == RINGING) stopRing(); st = ACCEPTING; since = now; send(peerCall, acceptText(par), TAG_ACCEPT); }
  void enter(uint32_t now) { st = IN_CALL; since = now; lastActive = now; heardPeer = false; blind = false; push(A_PAUSE_APRS); push(A_SWITCH_VOICE, peerCall); }
  void leave(Reason r, bool sendBye) { if (sendBye) push(A_SEND_BYE, peerCall); push(A_SWITCH_APRS); push(A_RESUME_APRS); finish(r); }
};
}  // namespace vc
