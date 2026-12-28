// Two complete stations (message engine + call logic + glue) exchanging frames over a simulated air that can lose frames.
#include <stdio.h>
#include <map>
#include <functional>
#include "voicehost.h"
#include "aprs.h"
using namespace vc;
static int fails = 0;
static void expect(bool ok, const char *what) { if (!ok) { fails++; printf("FAIL: %s\n", what); } }

struct Station {
  std::vector<std::string> infos; std::string name; msg::Messenger M; Call C; Host H; bool onVoice = false, paused = false, ringing = false; int dropNext = 0, framesSent = 0; uint32_t lastTick = 0;
  Station(const std::string &n) : name(n), C(n), H(M, C) { M.setCall(n.c_str()); C.enabled = true; }
};
struct Air {
  Station &a, &b; uint32_t now = 1000; std::function<bool(Station &from, const std::string &text)> lose;
  Air(Station &x, Station &y) : a(x), b(y) {}
  Station &other(Station &s) { return &s == &a ? b : a; }
  void radio(Station &s) { for (auto &x : s.H.takeRadio()) switch (x.type) { case A_SWITCH_VOICE: s.onVoice = true; break; case A_SWITCH_APRS: s.onVoice = false; break; case A_PAUSE_APRS: s.paused = true; break; case A_RESUME_APRS: s.paused = false; break;
                                                                   case A_RING: s.ringing = true; break; case A_STOP_RING: s.ringing = false; break; default: break; } }
  void step(Station &s) {
    if (now - s.lastTick >= 1000) { s.lastTick = now; s.H.tick(now, 0); }
    radio(s);
    msg::TxItem it;
    if (!s.onVoice && s.M.nextTx(now, it)) {                       // on the voice channel the APRS radio is not used
      s.M.txDone(true, now); s.framesSent++; s.infos.push_back((it.direct ? "D " : "V ") + it.info);
      if (it.isAck) s.H.ackSent(it.to, now);
      std::string frame = s.name + ">APLRT1:" + it.info; Station &d = other(s);
      bool lost = s.dropNext > 0 ? (s.dropNext--, true) : (lose && lose(s, it.info));
      if (!lost && !d.onVoice) { msg::Parsed p = msg::parse(frame.c_str(), frame.size()); msg::Event ev = d.M.onRx(p, now, 0, -80); d.H.afterRx(ev, now, 0); radio(d); }
    }
    radio(s);
  }
  void run(uint32_t ms) { uint32_t end = now + ms; while (now < end) { step(a); step(b); now += 100; } }
  bool runUntil(std::function<bool()> done, uint32_t ms) { uint32_t end = now + ms; while (now < end) { step(a); step(b); now += 100; if (done()) return true; } return false; }
};
static bool inCall(Station &x) { return x.C.state() == IN_CALL && x.onVoice && x.paused; }

int main() {
  Params p;
  // ---- the whole call, B accepts by hand
  { Station A("K6ATV-4"), B("K6ATV-6"); Air air(A, B); uint32_t t0 = air.now;
    expect(A.H.call("K6ATV-6", p, air.now, 0), "A calls");
    expect(air.runUntil([&] { return B.C.state() == RINGING; }, 10000) && B.ringing, "B rings");
    uint32_t ringAt = air.now; air.run(1500); B.H.accept(air.now, 0);
    bool both = air.runUntil([&] { return inCall(A) && inCall(B); }, 20000);
    expect(both, "both end up on the voice channel with APRS paused");
    printf("   (ring after %u ms, in the call after %u ms from the call)\n", (unsigned)(ringAt - t0), (unsigned)(air.now - t0));
    expect(A.M.conversations().empty() && B.M.conversations().empty() && A.M.unreadTotal() == 0 && B.M.unreadTotal() == 0, "no call control message ever shows in the lists");
    expect(A.M.m.empty() && B.M.m.empty(), "and none is left in the stores");
    expect(A.C.params() == p && B.C.params() == p, "both use the requested settings");
    A.H.end(air.now, 0); air.radio(A); expect(A.C.state() == IDLE && !A.onVoice && !A.paused, "A ends the call and is back on APRS");
  }
  // ---- B's ack of the request never arrives, but its OK does: after the call nobody repeats the old request
  { Station A("K6ATV-4"), B("K6ATV-6"); Air air(A, B); air.lose = [&](Station &from, const std::string &text) { return &from == &B && text.find(":ack") != std::string::npos; };
    A.H.call("K6ATV-6", p, air.now, 0); air.runUntil([&] { return B.C.state() == RINGING; }, 10000); air.run(1500); B.H.accept(air.now, 0);
    expect(air.runUntil([&] { return inCall(A) && inCall(B); }, 20000), "the call is up without the ack of the request");
    A.H.end(air.now, 0); air.radio(A); air.run(40000);
    int requests = 0; for (auto &i : A.infos) if (i.find("VOICE? ") != std::string::npos) requests++;
    expect(requests <= 2, "the old request is not sent again once the call is over"); printf("   (requests sent: %d)\n", requests); }
  // ---- the first request is lost: the fast retry saves it
  { Station A("K6ATV-4"), B("K6ATV-6"); Air air(A, B); A.dropNext = 1; A.H.call("K6ATV-6", p, air.now, 0);
    expect(air.runUntil([&] { return B.C.state() == RINGING; }, 19000), "B still rings, from the retry (within the 20 s)"); B.H.accept(air.now, 0);
    expect(air.runUntil([&] { return inCall(A) && inCall(B); }, 20000), "and the call goes through"); }
  // ---- B's OK is lost once
  { Station A("K6ATV-4"), B("K6ATV-6"); Air air(A, B); A.H.call("K6ATV-6", p, air.now, 0); air.runUntil([&] { return B.C.state() == RINGING; }, 10000);
    air.run(200); B.dropNext = 2;                                  // B's ack of the request (already queued) and then its OK are lost... see below
    B.H.accept(air.now, 0);
    expect(air.runUntil([&] { return inCall(A) && inCall(B); }, 25000), "a lost frame around the OK is recovered"); }
  // ---- A's acknowledgement of B's OK is lost: A is on the voice channel alone and B never joins; both come back by themselves
  { Station A("K6ATV-4"), B("K6ATV-6"); Air air(A, B); A.H.call("K6ATV-6", p, air.now, 0); air.runUntil([&] { return B.C.state() == RINGING; }, 10000); air.run(3000);
    B.H.accept(air.now, 0);
    air.runUntil([&] { return A.C.state() == CONNECTING || A.C.state() == IN_CALL; }, 8000);
    A.dropNext = 1;                                                  // the next frame A sends is its ack: lost
    expect(air.runUntil([&] { return A.C.state() == IDLE && B.C.state() == IDLE; }, 60000), "after a lost ack both end up idle again");
    expect(!A.onVoice && !B.onVoice && !A.paused && !B.paused && B.C.reason() == R_FAILED && A.C.reason() == R_FAILED, "back on APRS, the call marked failed on both sides"); }
  // ---- decline: the lists stay clean and B stops ringing
  { Station A("K6ATV-4"), B("K6ATV-6"); Air air(A, B); A.H.call("K6ATV-6", p, air.now, 0); air.runUntil([&] { return B.C.state() == RINGING; }, 10000); B.H.decline(air.now, 0);
    expect(air.runUntil([&] { return A.C.state() == IDLE; }, 10000) && A.C.reason() == R_DECLINED && !B.ringing && A.M.conversations().empty() && B.M.conversations().empty(), "declined, nothing left over"); }
  // ---- nobody home: everything is lost
  { Station A("K6ATV-4"), B("K6ATV-6"); Air air(A, B); air.lose = [](Station &, const std::string &) { return true; }; A.H.call("K6ATV-6", p, air.now, 0);
    expect(air.runUntil([&] { return A.C.state() == IDLE; }, 35000) && (A.C.reason() == R_NO_ANSWER || A.C.reason() == R_FAILED) && !A.onVoice && A.M.conversations().empty(), "no answer or failure within 35 s, still on APRS"); }
  // ---- an ordinary text message still works and shows
  { Station A("K6ATV-4"), B("K6ATV-6"); Air air(A, B); const char *err = nullptr; A.M.send("K6ATV-6", "see you at 5", air.now, 0, &err);
    air.run(8000); expect(B.M.conversations().size() == 1 && B.M.unreadTotal() == 1 && B.M.m.size() == 1 && B.C.state() == IDLE, "an ordinary message is untouched by the voice glue"); }
  // ---- an ordinary message that merely mentions voice
  { Station A("K6ATV-4"), B("K6ATV-6"); Air air(A, B); const char *err = nullptr; A.M.send("K6ATV-6", "voice mail is broken", air.now, 0, &err);
    air.run(8000); expect(B.M.conversations().size() == 1 && B.M.unreadTotal() == 1, "'voice mail is broken' is text"); }
  // ---- a decline is sent once, and everything about a call goes direct
  { Station A("K6ATV-4"), B("K6ATV-6"); Air air(A, B); A.H.call("K6ATV-6", p, air.now, 0); air.runUntil([&] { return B.C.state() == RINGING; }, 10000);
    B.dropNext = 0; B.H.decline(air.now, 0); air.run(120000);
    int declines = 0; for (auto &i : B.infos) if (i.find("VOICE NO") != std::string::npos) declines++;
    expect(declines == 1, "the decline went out exactly once");
    bool allDirect = true; for (auto &i : A.infos) if (i[0] != 'D') allDirect = false; for (auto &i : B.infos) if (i[0] != 'D') allDirect = false;
    expect(allDirect && !A.infos.empty() && !B.infos.empty(), "every request, answer and acknowledgement of a call is sent direct (no digipeater path)");
    expect(A.M.m.empty() && B.M.m.empty(), "nothing left in the stores"); }
  { Station A("K6ATV-4"), B("K6ATV-6"); Air air(A, B); const char *err = nullptr; A.M.send("K6ATV-6", "hello", air.now, 0, &err); air.run(10000);
    bool viaPath = false; for (auto &i : A.infos) if (i[0] == 'V') viaPath = true; for (auto &i : B.infos) if (i[0] == 'V') viaPath = true;
    expect(viaPath, "an ordinary message and its ack still use the path"); }
  // ---- a phone on B answers calls: B neither rings nor replies, but acknowledges; a call B makes itself still works
  { Station A("K6ATV-4"), B("K6ATV-6"); Air air(A, B); B.H.phoneAnswers = true; A.H.call("K6ATV-6", p, air.now, 0); air.run(20000);
    expect(B.C.state() == IDLE && !B.ringing && B.M.m.empty(), "the phone's call: the radio stays quiet and lists nothing");
    bool acked = false, spoke = false; for (auto &i : B.infos) { if (i.find(":ack") != std::string::npos) acked = true; if (i.find("VOICE") != std::string::npos) spoke = true; }
    expect(acked && !spoke, "the request is acknowledged and not answered"); }
  { Station A("K6ATV-4"), B("K6ATV-6"); Air air(A, B); A.H.phoneAnswers = true; A.H.call("K6ATV-6", p, air.now, 0);
    expect(air.runUntil([&] { return B.C.state() == RINGING; }, 10000), "rings at the other end"); B.H.accept(air.now, 0);
    expect(air.runUntil([&] { return inCall(A) && inCall(B); }, 20000), "a call made on the radio itself still completes"); }
  if (!fails) printf("all voicehost tests passed\n"); return fails ? 1 : 0;
}
