// Where we are in the menu and what each input does. Plain C++, tested in test/host.
#pragma once
#include <stdint.h>
#include "../loraparams.h"

enum Screen { SC_HOME, SC_MENU, SC_BEACON, SC_MSGS, SC_MSG, SC_REPLY, SC_CONFIRM, SC_POPUP, SC_STATIONS, SC_GPS,
              SC_SETTINGS, SC_VALUE, SC_PHONE, SC_POWEROFF, SC_TOAST, SC_HEARD, SC_RADIO, SC_CUSTOM, SC_FREQ, SC_PAIR, SC_DISPMENU };
enum Input { IN_NEXT, IN_SELECT, IN_BACK, IN_HOME };
enum Toast { T_BEACON, T_REPLY, T_POWEROFF, T_PHONE };

static const int TOP_N = 5, BEACON_N = 2, MSG_N = 2, REPLY_N = 3, SET_N = 8, VAL_COUNT = 9, DISP_N = 2;     // SET_N: what Settings lists; brightness sits under Display
enum { SET_BT, SET_RATE, SET_RADIO, SET_POWER, SET_DISPLAY, SET_SAVING, SET_PHONE, SET_OFF, SET_BRIGHT };
static const int VAL_N[VAL_COUNT] = {3, 5, 0, 3, 4, 2, 0, 0, 3};          // choices for the settings that open a value screen
static const int PRESET_CUSTOM = LORA_PRESET_COUNT, CUSTOM_N = 4, FREQ_DIGITS = 5;      // Custom rows: SF, bandwidth, frequency, done

// Frequencies are whole numbers of 100 Hz here (433.7750 MHz = 4337750). The editor changes one place at a time: tens of MHz, MHz,
// tenths, hundredths, and the last pair in the radio's 2.5 kHz steps (00 25 50 75). A digit that would leave the band is passed over.
static const long FREQ_PLACE[FREQ_DIGITS] = {100000, 10000, 1000, 100, 25};
inline long freqNextDigit(long f, int pos) {
  const long place = FREQ_PLACE[pos], span = pos == FREQ_DIGITS - 1 ? 4 : 10;
  const long d = (f / place) % span;
  for (long k = 1; k < span; k++) {
    const long g = f + ((d + k) % span - d) * place;
    if (loraFreqOk(g / 10000.0)) return g;
  }
  return f;
}

struct Menu {
  Screen sc = SC_HOME, from = SC_HOME;                        // from: where a popup or a notice returns to
  int top = 0, beacon = 0, msg = 0, reply = 0, set = 0, page = 0, pick = 0;
  int val[VAL_COUNT] = {0, 2, 0, 2, 1, 1, 0, 0, 1};                     // val[SET_BT]: btrules.h, 0 = off
  bool autoBeacon = true, replyFromPopup = false;
  Toast toast = T_BEACON;
  int sf = 12, bwi = 2;                                       // the channel: spreading factor, place in LORA_BW_LIST,
  long freq = 4337750, edit = 4337750;                        // and frequency (100 Hz units); edit: what the editor shows
  int disp = 0;                                               // Display: screen off, or brightness
  int row = 0, digit = 0;                                     // Custom: which row; Frequency: which place

  void show(Screen s) { sc = s; }
  void notice(Toast t, Screen back) { toast = t; from = back; sc = SC_TOAST; }
  void popup() {                                              // a message has arrived
    if (sc == SC_POPUP || sc == SC_REPLY || sc == SC_CONFIRM || sc == SC_FREQ) return;   // never pull the screen away from a reply
    from = sc == SC_TOAST || sc == SC_HEARD ? from : sc; msg = 0; sc = SC_POPUP;
  }

  // A packet has been heard: its card is shown over whatever is up, but never over a message or a reply. False = not shown.
  bool heard() {
    if (sc == SC_POPUP || sc == SC_REPLY || sc == SC_CONFIRM || sc == SC_FREQ || sc == SC_PAIR) return false;
    if (sc != SC_HEARD && sc != SC_TOAST) from = sc;
    sc = SC_HEARD; return true;
  }

  // A phone is pairing (or has just paired): shown over anything. False is never returned: the passkey must be seen.
  void pairing() { if (sc != SC_PAIR) { if (sc != SC_HEARD && sc != SC_TOAST) from = sc; sc = SC_PAIR; } }

  // Returns true if the screen content should slide: NEXT moved to another card.
  bool input(Input in) {
    if (in == IN_HOME) { sc = SC_HOME; return false; }
    if (sc == SC_TOAST || sc == SC_HEARD || sc == SC_PAIR) { sc = from; return false; }      // any press closes the card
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
          if (set == SET_PHONE) sc = SC_PHONE;
          else if (set == SET_DISPLAY) { disp = 0; sc = SC_DISPMENU; }
          else if (set == SET_RADIO) {
            const int i = loraPresetIndex(sf, LORA_BW_LIST[bwi], freq / 10000.0);
            pick = i < 0 ? PRESET_CUSTOM : i; sc = SC_RADIO;
          }
          else if (set == SET_OFF) sc = SC_POWEROFF;
          else { pick = val[set]; sc = SC_VALUE; }
        }
        break;
      case SC_VALUE:
        if (next) { pick = (pick + 1) % VAL_N[set]; return true; }
        if (sel) val[set] = pick;
        if (sel || back) {                                    // the two display choices go back to the Display screen
          const bool display = set == SET_DISPLAY || set == SET_BRIGHT;
          if (display) set = SET_DISPLAY;
          sc = display ? SC_DISPMENU : SC_SETTINGS;
        }
        break;
      case SC_DISPMENU:
        if (next) { disp = (disp + 1) % DISP_N; return true; }
        if (back) sc = SC_SETTINGS;
        if (sel) { set = disp ? SET_BRIGHT : SET_DISPLAY; pick = val[set]; sc = SC_VALUE; }
        break;
      case SC_RADIO:
        if (next) { pick = (pick + 1) % (PRESET_CUSTOM + 1); return true; }
        if (back) sc = SC_SETTINGS;
        if (sel) {
          if (pick == PRESET_CUSTOM) { row = 0; sc = SC_CUSTOM; }
          else { const LoraPreset &q = LORA_PRESETS[pick]; sf = q.sf; bwi = loraBwIndex(q.bwKHz); freq = (long)(q.mhz * 10000 + 0.5); sc = SC_SETTINGS; }
        }
        break;
      case SC_CUSTOM:
        if (next) row = (row + 1) % CUSTOM_N;
        if (back) sc = SC_RADIO;
        if (sel) {
          if (row == 0) sf = sf >= LORA_SF_MAX ? LORA_SF_MIN : sf + 1;
          else if (row == 1) bwi = (bwi + 1) % LORA_BW_COUNT;
          else if (row == 2) { edit = freq; digit = 0; sc = SC_FREQ; }
          else sc = SC_SETTINGS;
        }
        break;
      case SC_FREQ:
        if (next) edit = freqNextDigit(edit, digit);
        if (back) sc = SC_CUSTOM;                                  // the frequency stays as it was
        if (sel && ++digit >= FREQ_DIGITS) { freq = edit; digit = 0; sc = SC_CUSTOM; }
        break;
      case SC_PHONE: if (back) sc = SC_SETTINGS; break;             // held only: it closes the Wi-Fi network
      case SC_POWEROFF:
        if (sel) notice(T_POWEROFF, SC_SETTINGS);
        if (back) sc = SC_SETTINGS;
        break;
      default: break;
    }
    return false;
  }
};
