// Names and point markers for the vector map: which ones to try, and where they go so none covers another. Text always stays upright.
// Plain C++, tested in test/host/test_vrender.cpp.
#pragma once
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <vector>
#include <algorithm>

namespace vt {

enum LabelKind { LB_ROAD, LB_TRAIL, LB_POINT, LB_PEAK };
struct Run { float x0, y0, x1, y1; };                                    // a straight stretch of a line, on the screen
struct Candidate { char text[28]; float x, y, len; uint8_t prio, kind; float angle; uint8_t badge; std::vector<Run> runs; };   // runs: every stretch of the name in sight, until joinRuns. badge: which lettered circle a point gets (0 = none: peaks and lines). x, y: on the screen. len, angle: of the straight stretch of line it sits on
// The lettered circle for a kind of point, the same letters and colours as the raster tiles (tdtiles.py). A kind that has none is not shown:
// a bare dot would say nothing. `named` false: the letters say enough, no name is written.
struct Badge { const char *kind, *letters; uint32_t rgb; bool named; };
inline const Badge *badges(int &n) {
  static const Badge B[] = {{"", "", 0, false},
    {"campground", "C", 0x1E823C, true}, {"trailhead", "T", 0xC85A0A, true}, {"viewpoint", "V", 0x6E3296, true}, {"spring", "w", 0x1E64D2, true},
    {"water", "w", 0x1E64D2, false}, {"attraction", "*", 0x962878, true}, {"monument", "*", 0x962878, true}, {"museum", "M", 0x962878, true},
    {"exhibit", "*", 0x962878, true}, {"ranger", "R", 0x1E823C, true}, {"info", "i", 0x1E64D2, true}, {"restroom", "WC", 0x5A5A5A, false},
    {"parking", "P", 0x2850AA, false}, {"beach", "B", 0x1E64D2, true}, {"boat_launch", "B", 0x1E64D2, true}, {"shelter", "S", 0x5A5A5A, false}};
  n = (int)(sizeof B / sizeof B[0]); return B;
}
// Where something goes. Points and their names: x, y = the marker, or the text's top left. Names of lines: x, y = the middle of the text,
// which is written along the line at `angle` (degrees, clockwise on the screen, always -90..90 so it is never upside down).
struct Placed { int x, y; const Candidate *c; float angle; };
inline float uprightAngle(float deg) { while (deg > 90) deg -= 180; while (deg <= -90) deg += 180; return deg; }

// Names go along straight stretches. Pieces of a line that carry on in nearly the same direction (within `bend` degrees of how the stretch
// began) count as one stretch, so a straight street drawn with many points can still hold its whole name.
struct Stretch {
  float x0 = 0, y0 = 0, x1 = 0, y1 = 0, dir = 0; bool have = false;
  float best = 0, bx = 0, by = 0, bAngle = 0;                              // the longest so far: length, middle, direction
  static constexpr float RAD = 57.29577951f, BEND = 14.0f;
  std::vector<Run> *all = nullptr;                                           // if set, every stretch is also kept here
  void flush() {
    if (!have) return; have = false;
    if (all) all->push_back({x0, y0, x1, y1});
    float dx = x1 - x0, dy = y1 - y0, len = sqrtf(dx * dx + dy * dy);
    if (len > best) { best = len; bx = (x0 + x1) / 2; by = (y0 + y1) / 2; bAngle = uprightAngle(atan2f(dy, dx) * RAD); }
  }
  void add(float a0, float b0, float a1, float b1) {                        // one visible piece, in drawing order
    float dx = a1 - a0, dy = b1 - b0; if (dx * dx + dy * dy < 0.04f) return;
    float d = atan2f(dy, dx) * RAD;
    if (have && fabsf(a0 - x1) < 1.0f && fabsf(b0 - y1) < 1.0f) {
      float turn = fabsf(fmodf(d - dir + 540.0f, 360.0f) - 180.0f);
      if (turn <= BEND) { x1 = a1; y1 = b1; return; }
    }
    flush(); have = true; x0 = a0; y0 = b0; x1 = a1; y1 = b1; dir = d;
  }
};

// The pager's built-in font is plain ASCII: accented Latin letters (UTF-8) lose their accent, anything else becomes '?'.
inline void asciiName(char *out, size_t n, const char *in, size_t len) {
  static const char *L = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";     // U+00C0 .. U+00FF
  size_t o = 0;
  for (size_t i = 0; i < len && o + 1 < n; i++) {
    unsigned char c = (unsigned char)in[i];
    if (c < 0x80) out[o++] = (char)c;
    else if (c == 0xC3 && i + 1 < len) { unsigned char d = (unsigned char)in[++i]; out[o++] = (d >= 0x80 && d <= 0xBF) ? L[d - 0x80] : '?'; }
    else { if (c >= 0xE0) i += c >= 0xF0 ? 3 : 2; else i += 1; out[o++] = (c == 0xE2) ? '\'' : '?'; }        // curly quotes and dashes
  }
  out[o] = 0;
}
// A name too long for the small screen is cut at a word and ends in "...". At most SHORT_NAME_LEN characters come out.
static const size_t SHORT_NAME_LEN = 22;
inline void shortName(char *out, size_t n, const char *in) {
  size_t len = strlen(in);
  if (len <= SHORT_NAME_LEN) { snprintf(out, n, "%s", in); return; }
  size_t cut = SHORT_NAME_LEN - 3, k = cut;
  while (k > 8 && in[k] != ' ') k--;                                  // back to the end of a whole word, if that leaves enough
  if (in[k] == ' ') cut = k;
  while (cut > 0 && (in[cut - 1] == ' ' || in[cut - 1] == ',' || in[cut - 1] == '-' || in[cut - 1] == '(' || in[cut - 1] == '.')) cut--;
  snprintf(out, n, "%.*s...", (int)cut, in);
}
// Street and trail names the way maps write them: "South 2nd Street" -> "S 2nd St", so more of them fit. Only the road-type word at the END
// is shortened (so "Court Street" -> "Court St", and "Avenue of the Stars" stays), also when a direction follows it ("Main Street North" ->
// "Main St N"). A leading direction is shortened only with at least two words after it ("North Road" -> "North Rd").
inline void abbreviateStreet(char *s) {
  static const char *const TYPE[][2] = {{"Street", "St"}, {"Avenue", "Ave"}, {"Boulevard", "Blvd"}, {"Drive", "Dr"}, {"Road", "Rd"}, {"Lane", "Ln"}, {"Court", "Ct"},
    {"Place", "Pl"}, {"Circle", "Cir"}, {"Terrace", "Ter"}, {"Highway", "Hwy"}, {"Parkway", "Pkwy"}, {"Expressway", "Expy"}, {"Freeway", "Fwy"}, {"Trail", "Tr"}};
  static const char *const DIR[][2] = {{"North", "N"}, {"South", "S"}, {"East", "E"}, {"West", "W"}, {"Northeast", "NE"}, {"Northwest", "NW"}, {"Southeast", "SE"}, {"Southwest", "SW"}};
  const int MAXW = 12; char *at[MAXW]; int len[MAXW], n = 0;
  for (char *p = s; *p && n < MAXW;) { while (*p == ' ') p++; if (!*p) break; at[n] = p; while (*p && *p != ' ') p++; len[n] = (int)(p - at[n]); n++; }
  if (n < 2) return;
  const char *with[MAXW] = {nullptr};
  auto find = [&](const char *const (*T)[2], int count, int w) -> const char * { for (int i = 0; i < count; i++) if ((int)strlen(T[i][0]) == len[w] && strncmp(at[w], T[i][0], len[w]) == 0) return T[i][1]; return nullptr; };
  const int NT = (int)(sizeof TYPE / sizeof TYPE[0]), ND = (int)(sizeof DIR / sizeof DIR[0]);
  int last = n - 1;
  const char *tail = find(DIR, ND, last);
  if (tail && n >= 3 && find(TYPE, NT, n - 2)) { with[last] = tail; last = n - 2; }         // "... Street North"
  if (last >= 1) with[last] = find(TYPE, NT, last);
  if (n >= 3) with[0] = find(DIR, ND, 0);
  char out[96]; size_t o = 0;                                                              // every replacement is shorter than its word
  for (int w = 0; w < n; w++) { const char *t = with[w] ? with[w] : at[w]; int l = with[w] ? (int)strlen(with[w]) : len[w]; if (o && o < sizeof out - 1) out[o++] = ' '; for (int i = 0; i < l && o < sizeof out - 1; i++) out[o++] = t[i]; }
  out[o] = 0;
  if (o <= strlen(s)) memcpy(s, out, o + 1);
}
// "Forest Route 3N30", "FS 4N02", "N/A": a route number or a placeholder, not a name (the terrain viewer skips these too).
inline bool numberOnlyName(const char *s) {
  char t[28]; size_t n = 0; for (; s[n] && n < sizeof t - 1; n++) t[n] = (char)((s[n] >= 'A' && s[n] <= 'Z') ? s[n] + 32 : s[n]); t[n] = 0;
  if (!strcmp(t, "n/a") || !strcmp(t, "na") || !strcmp(t, "none") || !strcmp(t, "unnamed")) return true;
  static const char *P[] = {"forest service route ", "forest service road ", "national forest road ", "forest route ", "forest road ", "forest rt ", "nf road ", "fs route ", "fs road ", "fs ", "fr ", "nf "};
  for (const char *p : P) { size_t k = strlen(p); if (!strncmp(t, p, k) && t[k] >= '0' && t[k] <= '9' && !strchr(t + k, ' ')) return true; }
  return false;
}
// One candidate per name: a road comes in many pieces, and its name goes on the longest piece in sight.
inline void addCandidate(std::vector<Candidate> &v, const char *text, float x, float y, float len, uint8_t prio, uint8_t kind, float angle = 0) {
  if (!text[0]) return;
  for (Candidate &c : v) if (c.kind == kind && strcmp(c.text, text) == 0) { if (len > c.len) { c.len = len; c.x = x; c.y = y; c.angle = angle; } if (prio > c.prio) c.prio = prio; return; }
  Candidate c; snprintf(c.text, sizeof c.text, "%s", text); c.x = x; c.y = y; c.len = len; c.prio = prio; c.kind = kind; c.angle = angle; c.badge = 0; v.push_back(std::move(c));
}
// The same, for a line given as all its stretches in sight (they are joined by joinRuns once every piece of every tile has been drawn).
inline void addRuns(std::vector<Candidate> &v, const char *text, const std::vector<Run> &runs, uint8_t prio, uint8_t kind) {
  if (!text[0] || runs.empty()) return;
  for (Candidate &c : v) if (c.kind == kind && strcmp(c.text, text) == 0) { c.runs.insert(c.runs.end(), runs.begin(), runs.end()); if (prio > c.prio) c.prio = prio; return; }
  Candidate c; snprintf(c.text, sizeof c.text, "%s", text); c.x = c.y = c.len = c.angle = 0; c.prio = prio; c.kind = kind; c.badge = 0; c.runs = runs; v.push_back(std::move(c));
}
// Map data cuts a street into many pieces (often one a block, and again at tile edges), so no single piece may hold its name although the
// street runs straight for a long way. For each name: from each of its longer stretches, take every stretch lying along the same line
// (both ends within JOIN_OFF pixels of it) and join those with gaps of at most JOIN_GAP. The longest result is where the name goes.
// The two sides of a divided road lie further apart than JOIN_OFF and stay separate.
static const float JOIN_OFF = 4.0f, JOIN_GAP = 6.0f;
static const size_t JOIN_BASES = 6;                                       // only this many of the longest stretches are tried as the line
inline void joinRuns(std::vector<Candidate> &v) {
  static std::vector<std::pair<float, float>> on;
  for (Candidate &c : v) {
    if (c.runs.empty()) continue;
    auto length = [](const Run &r) { return (r.x1 - r.x0) * (r.x1 - r.x0) + (r.y1 - r.y0) * (r.y1 - r.y0); };
    size_t bases = std::min(c.runs.size(), JOIN_BASES);
    std::partial_sort(c.runs.begin(), c.runs.begin() + bases, c.runs.end(), [&](const Run &a, const Run &b) { return length(a) > length(b); });
    c.len = 0;
    for (size_t i = 0; i < bases; i++) {
      const Run &a = c.runs[i]; float dx = a.x1 - a.x0, dy = a.y1 - a.y0, l = sqrtf(dx * dx + dy * dy); if (l < 0.5f) continue;
      float ux = dx / l, uy = dy / l;
      on.clear();
      for (const Run &b : c.runs) {
        if (fabsf((b.x0 - a.x0) * uy - (b.y0 - a.y0) * ux) > JOIN_OFF || fabsf((b.x1 - a.x0) * uy - (b.y1 - a.y0) * ux) > JOIN_OFF) continue;
        float t0 = (b.x0 - a.x0) * ux + (b.y0 - a.y0) * uy, t1 = (b.x1 - a.x0) * ux + (b.y1 - a.y0) * uy;
        on.push_back({std::min(t0, t1), std::max(t0, t1)});
      }
      std::sort(on.begin(), on.end());
      float lo = on[0].first, hi = on[0].second;
      auto take = [&]() { if (hi - lo > c.len) { c.len = hi - lo; float m = (lo + hi) / 2; c.x = a.x0 + ux * m; c.y = a.y0 + uy * m; c.angle = uprightAngle(atan2f(uy, ux) * Stretch::RAD); } };
      for (auto &p : on) { if (p.first > hi + JOIN_GAP) { take(); lo = p.first; hi = p.second; } else if (p.second > hi) hi = p.second; }
      take();
    }
    c.runs.clear();
  }
}

struct Box { int x0, y0, x1, y1; };
inline bool boxHits(const std::vector<Box> &b, const Box &q) { for (const Box &r : b) if (q.x0 < r.x1 && q.x1 > r.x0 && q.y0 < r.y1 && q.y1 > r.y0) return true; return false; }
static const float TRAIL_OFFSET = 10.0f;      // how far a trail name's middle is from its trail, pixels (the plate is 12 high: a 4 px gap)
// What goes first, since whatever is placed first keeps its room:
//   1. the markers that matter on a trip (peaks, and kinds at MARKER_FIRST or above: trailhead, campground, water, ...)
//   2. street and trail names, so that city landmarks cannot crowd them out
//   3. the other markers (one that would sit on something already there is left out)
//   4. names of points, where there is still room; of city landmarks (attraction, monument, museum, exhibit) at most LANDMARK_NAMES
// Within each step the more useful come first. Nothing goes past the screen's edge (text there would wrap round to the other side).
// `keepClear`: places nothing may cover (my own marker).
static const uint8_t MARKER_FIRST = 72;
static const int LANDMARK_NAMES = 3;
inline bool landmarkBadge(uint8_t badge) { int n; const Badge *B = badges(n); return badge > 0 && badge < n && (B[badge].letters[0] == '*' || B[badge].letters[0] == 'M'); }
inline int markerHalfWidth(const Candidate &c) { if (c.kind == LB_PEAK) return 4; int n; const Badge *B = badges(n); return (c.badge < n && strlen(B[c.badge].letters) > 1) ? 9 : 7; }
inline void placeLabels(std::vector<Candidate> &v, int w, int h, const std::vector<Box> &keepClear, std::vector<Placed> &markers, std::vector<Placed> &names) {
  joinRuns(v);
  std::sort(v.begin(), v.end(), [](const Candidate &a, const Candidate &b) { return a.prio != b.prio ? a.prio > b.prio : a.len > b.len; });
  markers.clear(); names.clear();
  std::vector<Box> used = keepClear;
  std::vector<char> hasMarker(v.size(), 0);
  auto isPoint = [](const Candidate &c) { return c.kind == LB_POINT || c.kind == LB_PEAK; };
  auto marker = [&](size_t i) {
    const Candidate &c = v[i]; int rx = markerHalfWidth(c), ry = c.kind == LB_PEAK ? 4 : 7;
    Box m{(int)c.x - rx, (int)c.y - ry, (int)c.x + rx + 1, (int)c.y + ry + 1};
    if (m.x0 < 0 || m.y0 < 0 || m.x1 > w || m.y1 > h || boxHits(used, m)) return;
    used.push_back(m); hasMarker[i] = 1; markers.push_back({(int)c.x, (int)c.y, &c, 0});
  };
  for (size_t i = 0; i < v.size(); i++) if (isPoint(v[i]) && (v[i].kind == LB_PEAK || v[i].prio >= MARKER_FIRST)) marker(i);
  int landmarks = 0;
  for (int step = 2; step <= 4; step++) for (size_t i = 0; i < v.size(); i++) {
    const Candidate &c = v[i]; bool point = isPoint(c);
    if (step == 3) { if (point && !hasMarker[i] && c.kind != LB_PEAK && c.prio < MARKER_FIRST) marker(i); continue; }
    if (point != (step == 4)) continue;
    int tw = 6 * (int)strlen(c.text), th = 8;
    if (!point) {                                                            // a road or trail: along the line, centred on the stretch
      if (c.len < tw * 0.7f || c.len < 24) continue;                         // the stretch should hold most of the name, or it could belong anywhere
      // A street's name sits on the street. A trail's sits beside it, so the trail stays visible: above (as the text reads), else below.
      // The room a slanted name takes is checked as a row of small squares along it.
      float rad = c.angle / Stretch::RAD, ux = cosf(rad), uy = sinf(rad);
      int sides = c.kind == LB_TRAIL ? 2 : 1;
      // First the middle of the stretch. If something is there, or the name would leave the screen, it slides along the line: as far as
      // lining one end of the name up with that end of the stretch.
      float room = fabsf(c.len - tw) / 2;
      const float SLIDE[5] = {0, 0.5f, -0.5f, 1.0f, -1.0f};
      bool placed = false;
      for (int k = 0; k < (room >= 4 ? 5 : 1) && !placed; k++)
      for (int side = 0; side < sides && !placed; side++) {
        float off = c.kind == LB_TRAIL ? (side == 0 ? TRAIL_OFFSET : -TRAIL_OFFSET) : 0;
        float cx = c.x + ux * room * SLIDE[k] + uy * off, cy = c.y + uy * room * SLIDE[k] - ux * off;     // (uy, -ux) is "above" the text
        std::vector<Box> mine; bool free = true;
        int hr = c.kind == LB_TRAIL ? 6 : 5;                                  // a trail name sits on a plate, a little taller
        for (float d = -tw / 2.0f; free; d += 6) {
          float e = d > tw / 2.0f ? tw / 2.0f : d; int px = (int)lroundf(cx + ux * e), py = (int)lroundf(cy + uy * e);
          Box q{px - hr, py - hr, px + hr, py + hr};
          if (q.x0 < 0 || q.y0 < 0 || q.x1 > w || q.y1 > h || boxHits(used, q)) free = false; else mine.push_back(q);
          if (e >= tw / 2.0f) break;
        }
        if (!free) continue;
        used.insert(used.end(), mine.begin(), mine.end()); names.push_back({(int)lroundf(cx), (int)lroundf(cy), &c, c.angle});
        placed = true;
      }
      continue;
    }
    if (!hasMarker[i] || !c.text[0] || c.text[0] == ' ') continue;
    bool landmark = c.kind == LB_POINT && landmarkBadge(c.badge);
    if (landmark && landmarks >= LANDMARK_NAMES) continue;
    int gap = c.kind == LB_PEAK ? 6 : 9;                                    // from the marker's middle to the text
    int tries[2][2] = {{(int)c.x - tw / 2, (int)c.y + gap}, {(int)c.x - tw / 2, (int)c.y - gap - th}};      // centred below the marker; else centred above
    for (auto &t : tries) {
      Box q{t[0] - 2, t[1] - 1, t[0] + tw + 2, t[1] + th + 1};
      if (t[0] < 1 || t[1] < 1 || t[0] + tw > w - 1 || t[1] + th > h - 1 || boxHits(used, q)) continue;     // never past the edge: it would wrap round
      used.push_back(q); names.push_back({t[0], t[1], &c, 0}); if (landmark) landmarks++; break;
    }
  }
}
// The piece of a line segment that is inside the rectangle (Liang-Barsky). false = none of it.
inline bool clipSegment(float &x0, float &y0, float &x1, float &y1, float xmin, float ymin, float xmax, float ymax) {
  float dx = x1 - x0, dy = y1 - y0, t0 = 0, t1 = 1;
  float p[4] = {-dx, dx, -dy, dy}, q[4] = {x0 - xmin, xmax - x0, y0 - ymin, ymax - y0};
  for (int i = 0; i < 4; i++) {
    if (p[i] == 0) { if (q[i] < 0) return false; continue; }
    float r = q[i] / p[i];
    if (p[i] < 0) { if (r > t1) return false; if (r > t0) t0 = r; } else { if (r < t0) return false; if (r < t1) t1 = r; }
  }
  float ax = x0 + t0 * dx, ay = y0 + t0 * dy; x1 = x0 + t1 * dx; y1 = y0 + t1 * dy; x0 = ax; y0 = ay; return true;
}
}  // namespace vt
