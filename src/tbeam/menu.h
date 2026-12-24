// Where we are in the menu and what each input does. Plain C++, tested in test/host.
#pragma once
#include <stdint.h>

enum Screen { SC_HOME, SC_MENU, SC_BEACON, SC_MSGS, SC_MSG, SC_REPLY, SC_CONFIRM, SC_POPUP, SC_STATIONS, SC_GPS,
              SC_SETTINGS, SC_VALUE, SC_PHONE, SC_POWEROFF, SC_TOAST, SC_HEARD };
enum Input { IN_NEXT, IN_SELECT, IN_BACK, IN_HOME };
enum Toast { T_BEACON, T_REPLY, T_POWEROFF };

static const int TOP_N = 5, BEACON_N = 2, MSG_N = 2, REPLY_N = 3, SET_N = 7;
enum { SET_BT, SET_RATE, SET_POWER, SET_DISPLAY, SET_SAVING, SET_PHONE, SET_OFF };
static const int VAL_N[SET_N] = {0, 5, 3, 4, 2, 0, 0};          // choices for the settings that open a value screen

struct Menu {
  Screen sc = SC_HOME, from = SC_HOME;                        // from: where a popup or a notice returns to
  int top = 0, beacon = 0, msg = 0, reply = 0, set = 0, page = 0, pick = 0;
  int val[SET_N] = {1, 2, 2, 1, 1, 0, 0};                     // val[SET_BT]: 1 = on
  bool autoBeacon = true, replyFromPopup = false;
  Toast toast = T_BEACON;

  void show(Screen s) { sc = s; }
  void notice(Toast t, Screen back) { toast = t; from = back; sc = SC_TOAST; }
  void popup() {                                              // a message has arrived
    if (sc == SC_POPUP || sc == SC_REPLY || sc == SC_CONFIRM) return;   // never pull the screen away from a reply
    from = sc == SC_TOAST || sc == SC_HEARD ? from : sc; msg = 0; sc = SC_POPUP;
  }

  // A packet has been heard: its card is shown over whatever is up, but never over a message or a reply. False = not shown.
  bool heard() {
    if (sc == SC_POPUP || sc == SC_REPLY || sc == SC_CONFIRM) return false;
    if (sc != SC_HEARD && sc != SC_TOAST) from = sc;
    sc = SC_HEARD; return true;
  }

  // Returns true if the screen content should slide: NEXT moved to another card.
  bool input(Input in) {
    if (in == IN_HOME) { sc = SC_HOME; return false; }
    if (sc == SC_TOAST || sc == SC_HEARD) { sc = from; return false; }      // any press closes the card
    const bool next = in == IN_NEXT, sel = in == IN_SELECT, back = in == IN_BACK;
    switch (sc) {
      case SC_HOME: if (next || sel) { top = 0; sc = SC_MENU; } break;
      case SC_MENU:
        if (next) { top = (top + 1) % TOP_N; return true; }
        if (back) sc = SC_HOME;
        if (sel) {
          page = 0;
          if (top == 0) beacon = 0;                           // always opens at "send now"
          static const Screen S[TOP_N] = {SC_BEACON, SC_MSGS, SC_STATIONS, SC_GPS, SC_SETTINGS};
          sc = S[top];
        }
        break;
      case SC_BEACON:
        if (next) { beacon = (beacon + 1) % BEACON_N; return true; }
        if (back) sc = SC_MENU;
        if (sel) { if (beacon == 0) notice(T_BEACON, SC_BEACON); else autoBeacon = !autoBeacon; }
        break;
      case SC_MSGS:
        if (next) msg = (msg + 1) % MSG_N;
        if (sel) sc = SC_MSG;
        if (back) sc = SC_MENU;
        break;
      case SC_MSG:
        if (sel) { reply = 0; replyFromPopup = false; sc = SC_REPLY; }
        if (back) sc = SC_MSGS;
        break;
      case SC_POPUP:
        if (next) sc = from;                                  // BOOT closes too; the message stays in MESSAGES
        if (sel) { reply = 0; replyFromPopup = true; sc = SC_REPLY; }
        if (back) sc = from;
        break;
      case SC_REPLY:
        if (next) { reply = (reply + 1) % REPLY_N; return true; }
        if (sel) sc = SC_CONFIRM;
        if (back) sc = replyFromPopup ? from : SC_MSG;
        break;
      case SC_CONFIRM:
        if (sel) notice(T_REPLY, replyFromPopup ? from : SC_MSG);
        if (back) sc = SC_REPLY;
        break;
      case SC_STATIONS:
      case SC_GPS:
        if (next) page ^= 1;
        if (back) sc = SC_MENU;
        break;
      case SC_SETTINGS:
        if (next) { set = (set + 1) % SET_N; return true; }
        if (back) sc = SC_MENU;
        if (sel) {
          if (set == SET_BT) val[SET_BT] ^= 1;
          else if (set == SET_PHONE) sc = SC_PHONE;
          else if (set == SET_OFF) sc = SC_POWEROFF;
          else { pick = val[set]; sc = SC_VALUE; }
        }
        break;
      case SC_VALUE:
        if (next) { pick = (pick + 1) % VAL_N[set]; return true; }
        if (sel) { val[set] = pick; sc = SC_SETTINGS; }
        if (back) sc = SC_SETTINGS;
        break;
      case SC_PHONE: if (back || sel) sc = SC_SETTINGS; break;
      case SC_POWEROFF:
        if (sel) notice(T_POWEROFF, SC_SETTINGS);
        if (back) sc = SC_SETTINGS;
        break;
      default: break;
    }
    return false;
  }
};
