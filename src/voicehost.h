// LoRa Voice (experimental): the glue between the call logic (voicecall.h) and the message engine (messaging.h). Plain C++, tested in
// test/host/test_voicehost.cpp. The application calls:
//   afterRx(ev, now)      after Messenger::onRx(): a voice control message is taken from the message list and given to the call logic;
//   ackSent(to, now)      when an acknowledgement frame went out on the air (the call logic waits for ours before it goes to the voice channel);
//   tick(now, epoch)      about once a second and after the events above: sends what the call logic wants sent, watches the acknowledgements;
//   takeRadio()           what the radio side is to do: switch to the voice channel or back, pause or resume APRS, ring.
// The call logic's messages go out in FAST mode (messaging.h): retries at 6, 8, 10 and 12 s.
#pragma once
#include "messaging.h"
#include "voicecall.h"

namespace vc {
class Host {
public:
  Host(msg::Messenger &m, Call &c) : M(m), C(c) {}
  // A connected phone app has said that it answers calls itself: while this station has no call of its own, a call's words are taken
  // from the list (and acknowledged as usual) but it does not ring or answer.
  bool phoneAnswers = false;
  // true = the message just stored was a voice control message (it has been handled and removed: show nothing, play no sound).
  bool afterRx(msg::Event ev, uint32_t now, uint32_t epoch) {
    if (ev != msg::EV_NEW || M.m.empty()) return false;
    const msg::Msg &x = M.m.back();
    if (x.out || !msg::isVoiceText(x.text)) return false;
    const std::string from = x.peer, text = x.text; M.silentRemove(x.seq);
    if (phoneAnswers && C.state() == IDLE) return true;
    C.message(from, text.c_str(), now); settle(now, epoch); return true;
  }
  void voiceHeard(uint32_t now) { C.voiceHeard(now); }               // a voice packet (or report) from the other station
  void voiceSent(uint32_t now) { C.voiceActivity(now); }
  void ackSent(const std::string &to, uint32_t now) { if (to == C.peer()) C.incomingAckSent(now); }
  void tick(uint32_t now, uint32_t epoch) { C.tick(now); settle(now, epoch); }
  std::vector<Action> takeRadio() { std::vector<Action> a; a.swap(radio); return a; }
  // The user's keys go through here so that the messages they cause are sent at once.
  bool call(const std::string &to, const Params &p, uint32_t now, uint32_t epoch) { bool ok = C.userCall(to, p, now); settle(now, epoch); return ok; }
  void accept(uint32_t now, uint32_t epoch) { C.userAccept(now); settle(now, epoch); }
  void decline(uint32_t now, uint32_t epoch) { C.userDecline(); settle(now, epoch); }
  void end(uint32_t now, uint32_t epoch) { C.userEnd(now); settle(now, epoch); }
private:
  struct Pending { uint32_t seq; int tag; };
  msg::Messenger &M; Call &C; std::vector<Pending> pending; std::vector<Action> radio;
  // Sends the logic's messages, then looks at the ones sent earlier; repeats while that produces more.
  void settle(uint32_t now, uint32_t epoch) {
    for (int round = 0; round < 8; round++) {
      bool more = false;
      for (auto &a : C.take()) {
        more = true;
        if (a.type == A_SEND_MESSAGE) {
          const char *err = nullptr; uint32_t seq = M.send(a.peer.c_str(), a.text, now, epoch, &err, true);
          if (!seq) C.sendFailed(a.tag); else pending.push_back({seq, a.tag});
        } else radio.push_back(a);
      }
      for (size_t i = 0; i < pending.size();) {
        const msg::Msg *x = M.find(pending[i].seq); bool done = true;
        if (x && (pending[i].tag == TAG_DECLINE || pending[i].tag == TAG_CANCEL) && x->state != msg::S_QUEUED) { M.cancel(x->seq); M.silentRemove(x->seq); pending.erase(pending.begin() + i); more = true; continue; }    // sent once: nobody waits for an answer to these
        if (!x) C.sendFailed(pending[i].tag);
        else if (x->state == msg::S_ACKED) { const int tag = pending[i].tag; M.silentRemove(x->seq); C.acked(tag, now); }
        else if (x->state == msg::S_FAILED || x->state == msg::S_REJECTED || x->state == msg::S_CANCELLED) { const int tag = pending[i].tag; M.silentRemove(x->seq); C.sendFailed(tag); }
        else if ((pending[i].tag == TAG_REQUEST && C.state() != CALLING) || (pending[i].tag == TAG_ACCEPT && C.state() != ACCEPTING)) { M.cancel(x->seq); M.silentRemove(x->seq); }     // the call has moved on (answered, or over): no retries of the old request or answer
        else done = false;
        if (done) { pending.erase(pending.begin() + i); more = true; } else i++;
      }
      if (!more) break;
    }
  }
};
}  // namespace vc
