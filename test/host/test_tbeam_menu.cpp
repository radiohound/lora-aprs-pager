// Build: c++ -std=c++17 -Wall -o /tmp/t test/host/test_tbeam_menu.cpp && /tmp/t
#include <cassert>
#include <cstdio>
#include <vector>
#include "../../src/tbeam/webform.h"
#include "../../src/tbeam/btrules.h"
#include "../../src/tbeam/buttons.h"
#include "../../src/tbeam/menu.h"
#include "../../src/tbeam/config.h"
#include <string>
#include <map>

static std::vector<BtnEvent> run(uint32_t pressMs) {
  Button b; std::vector<BtnEvent> out;
  for (uint32_t t = 0; t < pressMs + 200; t++) { BtnEvent e = b.update(t < pressMs, t); if (e != BTN_NONE) out.push_back(e); }
  return out;
}

int main() {
  assert(run(10).empty());                                   // bounce
  assert((run(100) == std::vector<BtnEvent>{BTN_CLICK}));
  auto h = run(700); assert(h[0] == BTN_HOLD); for (auto e : h) assert(e != BTN_CLICK);
  int longs = 0; for (auto e : run(2500)) longs += e == BTN_LONG; assert(longs == 1);

  Menu m;                                                    // IO17 three times from home sends a beacon
  m.input(IN_SELECT); m.input(IN_SELECT); m.input(IN_SELECT); assert(m.sc == SC_TOAST && m.toast == T_BEACON);
  m.input(IN_NEXT); assert(m.sc == SC_BEACON);
  m.input(IN_BACK); assert(m.sc == SC_MENU); m.input(IN_BACK); assert(m.sc == SC_HOME);

  m.input(IN_NEXT); for (int i = 0; i < TOP_N; i++) assert(m.input(IN_NEXT)); assert(m.top == 0);   // wraps

  Menu p; p.input(IN_SELECT); p.popup(); assert(p.sc == SC_POPUP);                 // quick reply from a popup
  p.input(IN_SELECT); p.input(IN_NEXT); assert(p.sc == SC_REPLY && p.reply == 1);
  p.input(IN_SELECT); assert(p.sc == SC_CONFIRM); p.popup(); assert(p.sc == SC_CONFIRM);
  p.input(IN_SELECT); assert(p.sc == SC_TOAST && p.toast == T_REPLY); p.input(IN_SELECT); assert(p.sc == SC_MENU);

  Menu e; e.sc = SC_MSGS; e.input(IN_SELECT); e.input(IN_NEXT); assert(e.sc == SC_MSGS && e.msg == 0);        // no messages: nothing to open
  e.msgCount = 3; e.input(IN_NEXT); e.input(IN_NEXT); assert(e.msg == 2); e.input(IN_SELECT); assert(e.sc == SC_MSG);
  e.popup(); assert(e.msg == 0); e.input(IN_NEXT); assert(e.sc == SC_MSG && e.msg == 2);                        // closing a popup returns to the one being read
  Menu q; q.sc = SC_GPS; q.popup(); q.input(IN_NEXT); assert(q.sc == SC_GPS);     // BOOT closes a popup

  Menu s; s.sc = SC_SETTINGS;
  s.input(IN_SELECT); assert(s.sc == SC_VALUE); s.input(IN_BACK); assert(s.sc == SC_SETTINGS && s.val[SET_BT] == 0);
  s.input(IN_NEXT); s.input(IN_SELECT); assert(s.sc == SC_VALUE);
  int was = s.val[SET_RATE]; s.input(IN_NEXT); s.input(IN_BACK); assert(s.val[SET_RATE] == was);   // back cancels
  s.input(IN_SELECT); s.input(IN_NEXT); s.input(IN_SELECT); assert(s.val[SET_RATE] == was + 1);
  s.input(IN_HOME); assert(s.sc == SC_HOME);
  Menu r; r.sc = SC_GPS; assert(r.heard() && r.sc == SC_HEARD); assert(r.heard()); r.input(IN_NEXT); assert(r.sc == SC_GPS);
  r.heard(); r.popup(); r.input(IN_BACK); assert(r.sc == SC_GPS);                       // a message over the card returns past it
  r.sc = SC_REPLY; assert(!r.heard() && r.sc == SC_REPLY);                               // never over a reply

  {
  Menu q; q.sc = SC_SETTINGS; q.set = SET_RADIO; q.input(IN_SELECT); assert(q.sc == SC_RADIO && q.pick == 0);
  q.input(IN_NEXT); q.input(IN_SELECT); assert(q.sc == SC_SETTINGS && q.sf == 7 && q.freq == 4337750 && q.bwi == 2);   // SF7 standard
  q.input(IN_SELECT); assert(q.pick == 1); q.input(IN_NEXT); q.input(IN_SELECT); assert(q.sc == SC_CUSTOM);
  q.input(IN_SELECT); assert(q.sf == 8);
  q.row = 2; q.input(IN_SELECT); assert(q.sc == SC_FREQ && !q.heard());
  q.input(IN_NEXT); assert(q.edit == 4437750); q.input(IN_BACK); assert(q.sc == SC_CUSTOM && q.freq == 4337750);        // cancelled
  q.input(IN_SELECT); for (int i = 0; i < 4; i++) q.input(IN_SELECT); q.input(IN_NEXT); q.input(IN_SELECT);
  assert(q.sc == SC_CUSTOM && q.freq == 4337775);
  assert(freqNextDigit(4337775, 4) == 4337700);                                     // 75 wraps to 00
  assert(freqNextDigit(4490000, 0) == 4290000 && freqNextDigit(4500000, 1) == 4500000);   // never out of the band
  }

  {
    PagerSettings s; s.gpsMoveSec = 120; int power = 1; std::string err; std::map<std::string, std::string> form, kept;
    for (const char *k : WEB_KEYS) { std::string v; assert(settingsText(s, k, v)); form[k] = v; }
    form["tbpwr"] = "2"; form["call"] = "w1aw-7"; form["sf"] = "7"; form["comment"] = "a \"quote\"";
    auto get = [&](const char *k, std::string &v) { if (!form.count(k)) return false; v = form[k]; return true; };
    auto keep = [&](const char *k, const char *v) { kept[k] = v; };
    assert(webApply(get, s, power, err, keep));
    assert(!strcmp(s.call, "W1AW-7") && s.sf == 7 && power == 2 && s.gpsMoveSec == 120 && kept["call"] == "W1AW-7" && kept["tbpwr"] == "2");
    assert(!strcmp(s.comment, "a \"quote\"") && kept["comment"] == "a \"quote\"");
    kept.clear(); form["freq"] = "500"; assert(!webApply(get, s, power, err, keep) && kept.empty() && s.sf == 7);   // all or nothing
    form["freq"] = "433.775"; form["path"] = "WIDE-1"; assert(!webApply(get, s, power, err, keep));
    form["path"] = "WIDE1-1"; form["gpssl"] = "0"; assert(webApply(get, s, power, err, keep) && !s.gpsSleep && kept["gpssl"] == "0");   // Power saving, on the page only
    form["gpssl"] = "1"; assert(webApply(get, s, power, err, keep) && s.gpsSleep);
  }

  {
    const char *msg = "W1AW>APRS::K6ATV-7  :hello{1", *pos = "W1AW>APRS:!3700.00N/12100.00W>";
    assert(btToPhone(BT_ALL, "K6ATV-14", pos, strlen(pos)) && !btToPhone(BT_OFF, "K6ATV-14", msg, strlen(msg)));
    assert(btToPhone(BT_MINE, "K6ATV-14", msg, strlen(msg)) && !btToPhone(BT_MINE, "K6ATV-14", pos, strlen(pos)) && !btToPhone(BT_MINE, "N6XYZ", msg, strlen(msg)));
    Menu b; b.sc = SC_SETTINGS; b.set = SET_BT; b.input(IN_SELECT); assert(b.sc == SC_VALUE); b.input(IN_NEXT); b.input(IN_NEXT); b.input(IN_SELECT); assert(b.val[SET_BT] == BT_MINE);
    b.pairing(); assert(b.sc == SC_PAIR && !b.heard()); b.input(IN_NEXT); assert(b.sc == SC_SETTINGS);
  }

  {
    Menu d; d.sc = SC_SETTINGS; d.set = SET_DISPLAY; d.input(IN_SELECT); assert(d.sc == SC_DISPMENU && d.disp == 0);
    d.input(IN_NEXT); d.input(IN_SELECT); assert(d.sc == SC_VALUE && d.set == SET_BRIGHT && d.pick == 1);
    d.input(IN_NEXT); d.input(IN_SELECT); assert(d.sc == SC_DISPMENU && d.set == SET_DISPLAY && d.val[SET_BRIGHT] == 2);                 // High, Medium, Low in that order
    d.input(IN_BACK); assert(d.sc == SC_SETTINGS && d.set == SET_DISPLAY);
  }

  // menu choices and the shared settings
  PagerSettings cfg; Menu a; menuFromSettings(a, cfg);
  assert(a.val[SET_RATE] == 4 && a.val[SET_POWER] == 1 && a.val[SET_DISPLAY] == 3 && a.val[SET_SAVING] == 1 && a.val[SET_BT] == 0 && !a.autoBeacon);
  std::map<std::string, std::string> saved; auto put = [&](const char *k, const char *v) { saved[k] = v; };
  Menu b = a; settingsFromMenu(cfg, a, b, put); assert(saved.empty());                     // nothing changed, nothing written
  b.val[SET_RATE] = 2; b.val[SET_DISPLAY] = 0; b.autoBeacon = true; settingsFromMenu(cfg, a, b, put);
  assert(saved.size() == 4 && saved["smart"] == "0" && saved["moving"] == "300" && saved["off"] == "0" && saved["auto"] == "1");
  PagerSettings back; std::string err;                                                     // what was saved loads again
  assert(settingsLoad([&](const char *k, std::string &v) { if (!saved.count(k)) return false; v = saved[k]; return true; }, back, err));
  Menu c; menuFromSettings(c, back); assert(c.val[SET_RATE] == 2 && c.val[SET_DISPLAY] == 0 && c.autoBeacon);
  Menu d = a; d.val[SET_POWER] = 0; saved.clear(); settingsFromMenu(cfg, a, d, put); assert(saved.size() == 1 && saved["tbpwr"] == "0");
  char loc[7]; locator(loc, 41.714775, -72.727260); assert(std::string(loc) == "FN31pr");    // the ARRL headquarters example

  puts("menu and button tests passed");
}
