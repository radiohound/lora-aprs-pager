// Messages: the pager's engine (messaging.h: acks, retries, duplicates), the inbox of received ones, and canned replies. Kept in flash.
// The radio answers its own messages, unless a connected app is seen doing it (inbox.h). Included once, from main.cpp.
#pragma once
#include <LittleFS.h>
#include "../messaging.h"
#include "../inbox.h"

static bool msgStore = false;
static uint32_t replySeq = 0; static bool replyTold = false;       // the reply being followed, and whether "sent" has been said
static void wake();

static uint32_t msgEpoch() { return everFix && gps.fix.epoch ? gps.fix.epoch + (millis() - fixAt) / 1000 : 0; }
static void msgBegin() {
  msgStore = LittleFS.begin(true, "/lfs", 4, "spiffs");
  File f = msgStore ? LittleFS.open("/msgs.bin", "r") : File();
  if (f) { std::string d(f.size(), 0); if (f.read((uint8_t *)&d[0], d.size()) == d.size()) M.deserialize((const uint8_t *)d.data(), d.size()); f.close(); }
  M.setCall(S.call); M.restoreTimers(millis()); M.startIds(esp_random());
  Serial.printf("messages: %u kept%s\n", (unsigned)M.m.size(), msgStore ? "" : " (flash storage not available)");
}
static void msgSave() {
  if (!msgStore) return;
  const std::string d = M.serialize(); File f = LittleFS.open("/msgs.bin", "w");
  if (f) { f.write((const uint8_t *)d.data(), d.size()); f.close(); }
}
// The received ones, newest first (places in M.m).
static std::vector<size_t> inbox() {
  std::vector<size_t> v; for (size_t i = M.m.size(); i-- > 0;) if (!M.m[i].out && !msg::isVoiceText(M.m[i].text)) v.push_back(i);
  return v;
}
static void msgFillOne(MsgLine &o, const msg::Msg &x) {
  snprintf(o.from, sizeof o.from, "%s", x.peer); snprintf(o.text, sizeof o.text, "%s", x.text);
  const uint32_t now = msgEpoch(); o.age[0] = 0;
  if (now && x.epoch && now >= x.epoch) ageText(o.age, sizeof o.age, now - x.epoch);
}
static void msgFillView() {
  const std::vector<size_t> v = inbox();
  menu.msgCount = (int)v.size();
  if (menu.msg >= menu.msgCount) menu.msg = menu.msgCount ? menu.msgCount - 1 : 0;
  view.cur = MsgLine();
  if (menu.msgCount) msgFillOne(view.cur, M.m[v[menu.msg]]);
  for (int i = 0; i < 2; i++) { const int k = menu.msg / 2 * 2 + i; view.list[i] = MsgLine(); if (k < menu.msgCount) msgFillOne(view.list[i], M.m[v[k]]); }
}
// A notice about a reply, unless something that must not be pulled away is up.
static void msgNotice(const char *a, const char *b) {
  const Screen s = menu.sc;
  if (s == SC_POPUP || s == SC_REPLY || s == SC_CONFIRM || s == SC_FREQ || s == SC_PAIR || s == SC_PHONE) return;
  wake(); snprintf(view.tx1, sizeof view.tx1, "%s", a); snprintf(view.tx2, sizeof view.tx2, "%s", b);
  menu.notice(T_REPLY, s == SC_TOAST || s == SC_HEARD ? menu.from : s); toastAt = millis(); redraw();
}
// A message or an ack addressed to us.
static void msgReceived(const msg::Parsed &p, float rssi, float snr) {
  if (p.kind == msg::K_ACK || p.kind == msg::K_REJ) {       // only answers to our own: the phone's are not ours to show
    bool ours = false; for (const msg::Msg &x : M.m) if (x.out && !strcmp(x.peer, p.from) && !strcmp(x.id, p.id)) ours = true;
    if (!ours) return;
  }
  M.setCall(S.call);
  const msg::Event ev = M.onRx(p, millis(), msgEpoch(), (int)rssi, (int)lroundf(snr * 4));
  char b[22];
  if (ev == msg::EV_NEW) {
    const Screen s = menu.sc;                                // whoever is reading stays on the same message
    if (s == SC_MSGS || s == SC_MSG || s == SC_REPLY || s == SC_CONFIRM || s == SC_POPUP) menu.msg++; else menu.msg = 0;
    wake(); menu.popup(); redraw();
  }
  else if (ev == msg::EV_ACKED) { snprintf(b, sizeof b, "%s got it", p.from); replySeq = 0; msgNotice("Delivered", b); }
  else if (ev == msg::EV_REJECTED) { snprintf(b, sizeof b, "by %s", p.from); replySeq = 0; msgNotice("Refused", b); }
}
// The canned reply chosen on the confirm screen, to the sender of the message at menu.msg. It goes out from msgTick().
static void msgReply(bool mayTransmit) {
  const std::vector<size_t> v = inbox();
  const char *err = nullptr; view.tx2[0] = 0;
  if (!mayTransmit) err = "Not over USB";
  else if (menu.msg >= (int)v.size()) err = "No message";
  else {
    char to[10]; snprintf(to, sizeof to, "%s", M.m[v[menu.msg]].peer);        // (send() may move the list)
    M.setCall(S.call);
    replySeq = M.send(to, REPLIES[menu.reply], millis(), msgEpoch(), &err); replyTold = false;
    if (replySeq) snprintf(view.tx1, sizeof view.tx1, "Sending to %s", to);
  }
  if (err) { snprintf(view.tx1, sizeof view.tx1, "NOT SENT"); snprintf(view.tx2, sizeof view.tx2, "%.21s", err); }
}
// Every pass: the next ack or reply, when the channel allows it; saving.
static void msgTick() {
  const uint32_t now = millis();
  msg::TxItem it;
  if (radioState == RADIOLIB_ERR_NONE && strcmp(S.call, "N0CALL") && txBack.allowed(now)) {
    M.setCall(S.call);
    if (M.nextTx(now, it)) {
      if (it.isAck && bleInbox.leaveAcks()) M.txDone(true, now);          // the connected app answers itself
      else {
        const std::string t = msg::tnc2(S.call, TOCALL, it.direct ? "" : S.path, it.info);
        unsigned char f[260]; int r = -1;
        if (t.size() + 3 <= sizeof f) {
          f[0] = 0x3C; f[1] = 0xFF; f[2] = 0x01; memcpy(f + 3, t.data(), t.size());
          r = radioSendAprs(f, t.size() + 3, POWER_CHIP_DBM[thermalLevel(thermal, menu.val[SET_POWER])], 3);
          if (r == 0) bleForward(f, t.size() + 3); else if (r != RADIO_BUSY) txBack.failed(millis());
        }
        M.txDone(r == 0, millis());
        Serial.printf("msg %s: %s\n", r == 0 ? "sent" : "NOT sent", t.c_str());
        if (r == 0 && it.seq == replySeq && replySeq && !replyTold) { replyTold = true; char a[22]; snprintf(a, sizeof a, "Sent to %s", it.to.c_str()); msgNotice(a, "Waiting for ack"); }
      }
    }
  }
  if (replySeq) {
    const msg::Msg *x = M.find(replySeq);
    if (x && x->state == msg::S_FAILED) { char b[22]; snprintf(b, sizeof b, "No ack from %s", x->peer); replySeq = 0; msgNotice("Not delivered", b); }
  }
  // one shown on this screen has been read (the phone's list goes by it)
  if (!screenOff && (menu.sc == SC_MSG || menu.sc == SC_REPLY)) {
    const std::vector<size_t> v = inbox();
    if (menu.msg >= 0 && menu.msg < (int)v.size() && !M.m[v[menu.msg]].read) { M.m[v[menu.msg]].read = true; M.changed = true; }
  }
  static uint32_t changedAt = 0;
  if (M.changed) { if (!changedAt) changedAt = now | 1; if (now - changedAt > 3000) { msgSave(); M.changed = false; changedAt = 0; } }
}
