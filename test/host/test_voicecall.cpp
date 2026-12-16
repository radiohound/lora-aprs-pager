// Two (or three) simulated stations that deliver each other's messages, to try the whole call.
#include <stdio.h>
#include <map>
#include "voicecall.h"
using namespace vc;
static int fails = 0;
static void expect(bool ok, const char *what) { if (!ok) { fails++; printf("FAIL: %s\n", what); } }

struct Station {
  std::string name; Call call; bool onVoice = false, aprsPaused = false, ringing = false; Params voiceParams; int byesSent = 0, msgsSent = 0, rings = 0;
  std::vector<std::string> sent;            // every message text it sent
  Station(const std::string &n) : name(n), call(n) { call.enabled = true; }
};
struct Net {
  std::map<std::string, Station *> st; bool dropMessages = false;            // dropMessages: the radio loses every message
  void add(Station &s) { st[s.name] = &s; }
  // carries out everything the stations have decided, until nothing is left to do
  void pump(uint32_t now) {
    for (int round = 0; round < 20; round++) {
      bool any = false;
      for (auto &kv : st) {
        Station &s = *kv.second;
        for (auto &a : s.call.take()) {
          any = true;
          switch (a.type) {
            case A_SEND_MESSAGE: {
              s.sent.push_back(a.text); s.msgsSent++;
              auto it = st.find(a.peer);
              if (dropMessages || it == st.end()) { s.call.sendFailed(a.tag); break; }
              Station &d = *it->second; bool voice = d.call.message(s.name, a.text.c_str(), now);
              if (voice) { s.call.acked(a.tag, now); d.call.incomingAckSent(now); }                   // the other station acknowledged; its ack went out
              break; }
            case A_SEND_BYE: { s.byesSent++; auto it = st.find(a.peer); if (it != st.end()) it->second->call.bye(s.name, now); break; }
            case A_SWITCH_VOICE: s.onVoice = true; s.voiceParams = a.params; break;
            case A_SWITCH_APRS: s.onVoice = false; break;
            case A_PAUSE_APRS: s.aprsPaused = true; break;
            case A_RESUME_APRS: s.aprsPaused = false; break;
            case A_RING: s.ringing = true; s.rings++; break;
            case A_STOP_RING: s.ringing = false; break;
          }
        }
      }
      if (!any) break;
    }
  }
};

int main() {
  { vc::Msg m; bool ok = vc::parseMessage("VOICE? 433.200 SF7 2401", m); if (!(ok && m.hasParams && m.p.rate == vl::RATE_2400EC)) { printf("FAIL: a request for 2400 EC parses\n"); return 1; }
    ok = vc::parseMessage("VOICE? 433.200 SF8 2401", m); if (!(ok && !m.hasParams)) { printf("FAIL: 2400 EC at SF8 is refused as bad parameters\n"); return 1; } }
  Params p; // 433.200 SF7 2400
  // ---- the messages
  Msg m;
  expect(requestText(p) == "VOICE? 433.200 SF7 2400" && acceptText(p) == "VOICE OK 433.200 SF7 2400", "message texts");
  expect(requestText(p).size() <= 67, "fits an APRS message (67 characters)");
  expect(parseMessage("VOICE? 433.200 SF7 2400", m) && m.kind == M_REQUEST && m.hasParams && m.p == p, "request parses");
  expect(parseMessage("  voice?   433.2  sf5  3200 ", m) && m.kind == M_REQUEST && m.hasParams && m.p.sf == 5 && m.p.rate == 3200, "case and spaces do not matter");
  expect(parseMessage("VOICE? 999.000 SF7 2400", m) && m.kind == M_REQUEST && !m.hasParams, "a request with an impossible frequency has no parameters");
  expect(parseMessage("VOICE? 433.200 SF3 2400", m) && !m.hasParams && parseMessage("VOICE? 433.200 SF7 1234", m) && !m.hasParams && parseMessage("VOICE?", m) && !m.hasParams, "bad spreading factor, bad rate, nothing at all");
  expect(parseMessage("VOICE OK 433.200 SF7 2400", m) && m.kind == M_ACCEPT && m.hasParams, "accept parses");
  expect(parseMessage("VOICE NO busy", m) && m.kind == M_DECLINE && m.why == "busy" && parseMessage("VOICE NO", m) && m.why.empty(), "decline, with and without a reason");
  expect(parseMessage("VOICE CANCEL", m) && m.kind == M_CANCEL, "cancel parses");
  expect(!parseMessage("hello voice", m) && !parseMessage("", m) && !parseMessage("VOICE", m) && !parseMessage("VOICEMAIL? yes", m) && !parseMessage("VOICE MAYBE", m), "ordinary text is not a voice message");

  // ---- a whole call
  { Station a("K6ATV-4"), b("K6ATV-6"); Net n; n.add(a); n.add(b); uint32_t t = 1000;
    expect(a.call.userCall("K6ATV-6", p, t), "A can call"); n.pump(t);
    expect(a.call.state() == CALLING && b.call.state() == RINGING && b.ringing && b.call.peer() == "K6ATV-4" && b.call.params() == p, "B rings with A's settings");
    expect(a.call.secondsLeft(t) == 28 && b.call.secondsLeft(t + 5000) == 15, "countdowns: 28 s for the caller once it is ringing there, 20 s for the callee");
    t += 3000; b.call.userAccept(t); n.pump(t);
    expect(a.call.state() == IN_CALL && b.call.state() == IN_CALL && !b.ringing, "both in the call");
    expect(a.onVoice && b.onVoice && a.aprsPaused && b.aprsPaused && a.voiceParams == p && b.voiceParams == p, "both on the voice channel with APRS paused");
    t += 5000; a.call.voiceActivity(t); a.call.tick(t); b.call.tick(t); expect(a.call.state() == IN_CALL, "talking keeps it alive");
    t += 2000; a.call.userEnd(t); n.pump(t);
    expect(a.call.state() == IDLE && b.call.state() == IDLE && !a.onVoice && !b.onVoice && !a.aprsPaused && !b.aprsPaused, "both back on the normal channel, APRS resumed");
    expect(b.call.reason() == R_PEER_ENDED && a.call.reason() == R_USER_ENDED && a.byesSent == 1, "the reasons, one bye");
  }
  // ---- declined, busy, off
  { Station a("K6ATV-4"), b("K6ATV-6"); Net n; n.add(a); n.add(b);
    a.call.userCall("K6ATV-6", p, 0); n.pump(0); b.call.userDecline(); n.pump(0);
    expect(a.call.state() == IDLE && a.call.reason() == R_DECLINED && b.call.state() == IDLE && !b.ringing && std::string(reasonText(a.call.reason())) == "Declined", "declined");
    b.call.enabled = false; a.call.userCall("K6ATV-6", p, 100); n.pump(100);
    expect(a.call.state() == IDLE && a.call.reason() == R_OFF && b.call.state() == IDLE && b.rings == 1, "voice off there: declined at once, no ring");
    b.call.enabled = true; Station c("K6ATV-9"); n.add(c);
    a.call.userCall("K6ATV-6", p, 200); n.pump(200); expect(b.call.state() == RINGING, "B rings again");
    c.call.userCall("K6ATV-6", p, 250); n.pump(250);
    expect(c.call.state() == IDLE && c.call.reason() == R_BUSY && b.call.peer() == "K6ATV-4", "a second caller gets busy and B keeps the first");
  }
  // ---- nobody answers, the caller cancels, the request is lost
  { Station a("K6ATV-4"), b("K6ATV-6"); Net n; n.add(a); n.add(b);
    a.call.userCall("K6ATV-6", p, 0); n.pump(0);
    a.call.tick(27999); expect(a.call.state() == CALLING, "not yet"); a.call.tick(28000); n.pump(28000);
    expect(a.call.state() == IDLE && a.call.reason() == R_NO_ANSWER && b.call.state() == IDLE && b.call.reason() == R_MISSED && !b.ringing, "no answer: A gives up and B's ringing stops (missed call)");
    a.call.userCall("K6ATV-6", p, 30000); n.pump(30000); a.call.userEnd(30500); n.pump(30500);
    expect(a.call.state() == IDLE && a.call.reason() == R_CANCELLED && b.call.state() == IDLE && b.call.reason() == R_MISSED, "A cancels while it rings");
    Station c("K6ATV-9"); n.add(c); b.call.tick(0);
    n.dropMessages = true; c.call.userCall("K6ATV-6", p, 40000); n.pump(40000); expect(c.call.state() == IDLE && c.call.reason() == R_FAILED, "the request could not be delivered: failed at once");
    n.dropMessages = false; b.call.tick(60000); expect(b.call.state() == IDLE, "B stays idle");
    Station d("K6ATV-1"); n.add(d); d.call.userCall("K6ATV-6", p, 70000); n.pump(70000); b.call.tick(90000); n.pump(90000); expect(b.call.state() == IDLE && b.call.reason() == R_MISSED && !b.ringing, "B did not answer in time: missed call");
  }
  // ---- the accept does not get through
  { Station a("K6ATV-4"), b("K6ATV-6"); Net n; n.add(a); n.add(b);
    a.call.userCall("K6ATV-6", p, 0); n.pump(0); n.dropMessages = true; b.call.userAccept(1000); n.pump(1000);
    expect(b.call.state() == IDLE && b.call.reason() == R_FAILED && !b.onVoice, "the callee's OK was never acknowledged: it does not switch");
    n.dropMessages = false; a.call.tick(28000); n.pump(28000); expect(a.call.state() == IDLE && a.call.reason() == R_NO_ANSWER, "the caller times out");
  }
  { Station a("K6ATV-4"), b("K6ATV-6"); Net n; n.add(a); n.add(b);                       // the caller hears OK but its own acknowledgement never goes out: it goes anyway after 12 s
    a.call.userCall("K6ATV-6", p, 0); n.pump(0); a.call.message("K6ATV-6", "VOICE OK 433.200 SF7 2400", 1000); expect(a.call.state() == CONNECTING && !a.onVoice, "the caller waits for its acknowledgement");
    a.call.tick(12999); n.pump(12999); expect(a.call.state() == CONNECTING, "still waiting"); a.call.tick(13000); n.pump(13000); expect(a.call.state() == IN_CALL && a.onVoice, "then goes");
  }
  // ---- the callee's OK gets no acknowledgement (the caller's ack was lost and it is already on the voice channel): the callee goes there anyway
  { Call b("K6ATV-6"); b.enabled = true; b.message("K6ATV-4", "VOICE? 433.200 SF7 2400", 0); expect(b.state() == RINGING, "rings"); b.userAccept(1000); b.take();
    b.tick(1000 + ACCEPT_MS - 1); expect(b.state() == ACCEPTING, "still waiting for the ack");
    b.tick(1000 + ACCEPT_MS); bool sw = false; for (auto &a : b.take()) if (a.type == A_SWITCH_VOICE) sw = true;
    expect(b.state() == IN_CALL && sw, "no ack in time: it joins the voice channel anyway");
    b.tick(1000 + ACCEPT_MS + CONNECT_MS - 1); expect(b.state() == IN_CALL, "listens for the caller");
    b.tick(1000 + ACCEPT_MS + CONNECT_MS); expect(b.state() == IDLE && b.reason() == R_FAILED, "nobody there after 12 s: given up (not after 30 s)"); }
  { Call b("K6ATV-6"); b.enabled = true; b.message("K6ATV-4", "VOICE? 433.200 SF7 2400", 0); b.userAccept(1000); b.take(); b.tick(1000 + ACCEPT_MS); b.take();
    b.voiceHeard(1000 + ACCEPT_MS + 3000); b.tick(1000 + ACCEPT_MS + CONNECT_MS + 5000); expect(b.state() == IN_CALL, "the caller's hello was heard: the call stays up"); }
  // ---- a different spreading factor in the OK: not our call
  { Station a("K6ATV-4"); Net n; n.add(a); a.call.userCall("K6ATV-6", p, 0); n.pump(0);
    a.call.message("K6ATV-6", "VOICE OK 433.200 SF9 2400", 10); n.pump(10);
    expect(a.call.state() == IDLE && a.call.reason() == R_FAILED && !a.onVoice, "an OK with other settings is refused");
    expect(!a.call.userCall("K6ATV-6", Params{433.2f, 4, 2400}, 20) && !a.call.userCall("", p, 20) && !a.call.userCall("K6ATV-4", p, 20), "cannot call with bad settings, nobody, or yourself");
    a.call.enabled = false; expect(!a.call.userCall("K6ATV-6", p, 30), "cannot call with voice off");
  }
  // ---- a request with bad settings is declined
  { Station b("K6ATV-6"); Net n; n.add(b); expect(b.call.message("K6ATV-4", "VOICE? 433.200 SF2 2400", 0), "it is a voice message"); 
    auto acts = b.call.take(); expect(acts.size() == 1 && acts[0].text == "VOICE NO params" && b.call.state() == IDLE, "declined: settings"); }
  // ---- both call each other at once
  {
    Station a2("K6ATV-4"), b2("K6ATV-6"); a2.call.enabled = b2.call.enabled = true; Net n2; n2.add(a2); n2.add(b2); n2.dropMessages = true;
    a2.call.userCall("K6ATV-6", p, 0); b2.call.userCall("K6ATV-4", p, 0); a2.call.take(); b2.call.take();
    a2.call.message("K6ATV-6", requestText(p).c_str(), 10); b2.call.message("K6ATV-4", requestText(p).c_str(), 10);
    expect(a2.call.state() == CALLING && b2.call.state() == RINGING && b2.call.peer() == "K6ATV-4", "the higher call sign gives way: K6ATV-6 rings, K6ATV-4 keeps calling");
    n2.dropMessages = false; b2.call.userAccept(20); n2.pump(20); expect(a2.call.state() == IN_CALL && b2.call.state() == IN_CALL, "and the call goes through");
  }
  // ---- auto-accept for a base station
  { Station a("K6ATV-4"), b("K6ATV-6"); Net n; n.add(a); n.add(b); b.call.autoAccept = true; b.call.allow = {"K6ATV"};
    a.call.userCall("K6ATV-6", p, 0); n.pump(0);
    expect(a.call.state() == IN_CALL && b.call.state() == IN_CALL && b.rings == 0, "auto-accept for a listed call sign (any SSID)");
    a.call.userEnd(1000); n.pump(1000);
    Station c("W1AW"); n.add(c); c.call.userCall("K6ATV-6", p, 2000); n.pump(2000);
    expect(c.call.state() == CALLING && b.call.state() == RINGING && b.ringing, "an unlisted call sign rings like any call: no unattended transmission");
    b.call.userDecline(); n.pump(2000); b.call.allow = {"K6ATV-4"};
    Station d("K6ATV-5"); n.add(d); d.call.userCall("K6ATV-6", p, 3000); n.pump(3000); expect(b.call.state() == RINGING, "an entry with an SSID allows only that SSID"); b.call.userDecline(); n.pump(3000);
    // the rate limit: six an hour, then it rings
    b.call.allow = {"K6ATV-4"}; int auto_ok = 0; uint32_t t = 10000;
    for (int i = 0; i < 8; i++) { a.call.userCall("K6ATV-6", p, t); n.pump(t); if (b.call.state() == IN_CALL) auto_ok++; else if (b.call.state() == RINGING) { b.call.userDecline(); n.pump(t); }
                                  if (a.call.state() == IN_CALL) { a.call.userEnd(t); n.pump(t); } t += 60000; }
    expect(auto_ok == 5, "at most six automatic answers in an hour (one was used above): five more, then it rings");
    t += 3600000; a.call.userCall("K6ATV-6", p, t); n.pump(t); expect(b.call.state() == IN_CALL, "and again after the hour");
  }
  // ---- the call goes quiet
  { Station a("K6ATV-4"), b("K6ATV-6"); Net n; n.add(a); n.add(b); a.call.userCall("K6ATV-6", p, 0); n.pump(0); b.call.userAccept(100); n.pump(100);
    a.call.voiceHeard(100); b.call.voiceHeard(100);
    a.call.tick(30000); b.call.tick(30000); b.call.voiceActivity(30000); a.call.tick(60100); b.call.tick(60100); n.pump(60100);
    expect(a.call.state() == IDLE && a.call.reason() == R_INACTIVE && !a.onVoice && !a.aprsPaused, "A (nothing heard or sent for 60 s) leaves");
    expect(b.call.state() == IDLE && b.call.reason() == R_PEER_ENDED, "and B is told");
  }
  { Station a("K6ATV-4"), b("K6ATV-6"); Net n; n.add(a); n.add(b); a.call.userCall("K6ATV-6", p, 0); n.pump(0); b.call.userAccept(100); n.pump(100);
    a.call.voiceHeard(100); b.call.voiceHeard(100); a.call.userEnd(5000); a.call.take();                                              // A ends, but its bye never reaches B
    expect(a.call.state() == IDLE && b.call.state() == IN_CALL, "B does not know yet");
    b.call.tick(60099); n.pump(60099); expect(b.call.state() == IN_CALL, "B waits out its own 60 s (it last heard something at 0.1 s)");
    b.call.tick(60100); n.pump(60100); expect(b.call.state() == IDLE && b.call.reason() == R_INACTIVE && !b.onVoice && !b.aprsPaused, "then B leaves by itself and APRS resumes");
  }
  { Station a("K6ATV-4"), b("K6ATV-6"); Net n; n.add(a); n.add(b); a.call.userCall("K6ATV-6", p, 0); n.pump(0); b.call.userAccept(100); n.pump(100);
    a.call.bye("K6ATV-9", 200); expect(a.call.state() == IN_CALL, "a bye from somebody else does nothing");
    b.call.message("K6ATV-9", "VOICE? 433.200 SF7 2400", 300); auto acts = b.call.take(); expect(acts.size() == 1 && acts[0].text == "VOICE NO busy" && b.call.state() == IN_CALL, "a third station asking during a call hears busy");
    expect(!a.call.message("K6ATV-9", "see you at 5", 300), "an ordinary message during a call is not ours");
  }
  // ---- nobody is ever heard on the voice channel
  { Station a("K6ATV-4"), b("K6ATV-6"); Net n; n.add(a); n.add(b); a.call.userCall("K6ATV-6", p, 0); n.pump(0); b.call.userAccept(100); n.pump(100);
    a.call.tick(30099); n.pump(30099); expect(a.call.state() == IN_CALL, "not before 30 s");
    a.call.tick(30100); n.pump(30100); expect(a.call.state() == IDLE && a.call.reason() == R_FAILED && !a.onVoice && !a.aprsPaused && a.byesSent == 1, "30 s without hearing anybody: the call failed, back on APRS");
    expect(b.call.state() == IDLE && b.call.reason() == R_PEER_ENDED, "the other side is told by the bye");
  }
  { Station a("K6ATV-4"), b("K6ATV-6"); Net n; n.add(a); n.add(b); a.call.userCall("K6ATV-6", p, 0); n.pump(0); b.call.userAccept(100); n.pump(100);
    a.call.talked(34500); a.call.tick(34600); expect(a.call.state() == IN_CALL, "a 30 s first transmission: the call is not failed before the report can come");
    a.call.tick(34500 + 30000 - 1); expect(a.call.state() == IN_CALL, "still waiting for the report");
    a.call.tick(34500 + 30000); n.pump(64500); expect(a.call.state() == IDLE && a.call.reason() == R_FAILED, "but no report within 30 s of the end of the transmission: failed");
  }
  { Station a("K6ATV-4"), b("K6ATV-6"); Net n; n.add(a); n.add(b); a.call.userCall("K6ATV-6", p, 0); n.pump(0); b.call.userAccept(100); n.pump(100);
    a.call.talked(34500); a.call.voiceHeard(36000); a.call.talked(50000); a.call.tick(70000); expect(a.call.state() == IN_CALL, "once heard, talking again does not move the 30 s rule back");
  }
  { Station a("K6ATV-4"), b("K6ATV-6"); Net n; n.add(a); n.add(b); a.call.userCall("K6ATV-6", p, 0); n.pump(0); b.call.userAccept(100); n.pump(100);
    a.call.voiceHeard(10000); a.call.tick(40000); expect(a.call.state() == IN_CALL, "once the other side has been heard, the 30 s rule is over");
    a.call.tick(70000); expect(a.call.state() == IDLE && a.call.reason() == R_INACTIVE, "and only 60 s of quiet ends it");
    a.call.voiceHeard(80000); expect(a.call.state() == IDLE, "a late voice packet does nothing outside a call");
  }
  // ---- the caller's clock: 30 s for the request to be acknowledged, then 28 s for the answer
  { Call a("K6ATV-4"); a.enabled = true; a.userCall("K6ATV-6", p, 0); a.take();
    a.tick(29999); expect(a.state() == CALLING && a.secondsLeft(10000) == 20, "not delivered: 30 s"); a.tick(30000); expect(a.state() == IDLE && a.reason() == R_NO_ANSWER, "30 s without an acknowledgement: no answer"); }
  { Call a("K6ATV-4"); a.enabled = true; a.userCall("K6ATV-6", p, 0); a.take(); a.acked(TAG_REQUEST, 12000);
    expect(a.secondsLeft(12000) == 28 && a.secondsLeft(40000) == 0, "acknowledged: the answer clock starts"); a.tick(39999); expect(a.state() == CALLING, "28 s after the acknowledgement"); a.tick(40000); expect(a.state() == IDLE && a.reason() == R_NO_ANSWER, "then no answer");
    a.userCall("K6ATV-6", p, 50000); a.take(); a.acked(TAG_REQUEST, 52000); a.acked(TAG_REQUEST, 70000); a.tick(79999); expect(a.state() == CALLING, "a second acknowledgement does not restart the clock"); a.tick(80000); expect(a.state() == IDLE, "so it ends 28 s after the first"); }
  if (!fails) printf("all voicecall tests passed\n"); return fails ? 1 : 0;
}
