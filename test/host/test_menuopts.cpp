#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include "menuopts.h"
static int n = 0;
static void expect(bool ok, const char *what) { n++; if (!ok) { printf("FAIL: %s\n", what); exit(1); } }
static std::map<std::string, std::string> fields(const std::string &j) {          // the flat JSON of settingsToJson
  std::map<std::string, std::string> m; size_t i = 0;
  auto str = [&]() { std::string s; i++; while (i < j.size() && j[i] != '"') { if (j[i] == '\\') i++; s += j[i++]; } i++; return s; };
  while ((i = j.find('"', i)) != std::string::npos) { std::string k = str(); i++; std::string v; if (j[i] == '"') v = str(); else while (i < j.size() && j[i] != ',' && j[i] != '}') v += j[i++]; m[k] = v; }
  return m;
}
static bool valid(const PagerSettings &s, std::string &err) { auto m = fields(settingsToJson(s)); PagerSettings o; return settingsParse([&](const char *k, std::string &v) { auto it = m.find(k); if (it == m.end()) return false; v = it->second; return true; }, o, err); }
int main() {
  PagerSettings d; strcpy(d.call, "W1AW"); std::string e; expect(valid(d, e), "the defaults pass");
  int rows[MG_COUNT] = {0};
  for (int i = 0; i < MENU_OPT_COUNT; i++) { const MenuOpt &o = MENU_OPTS[i]; rows[o.group]++;
    if (o.kind != MO_FLAG && o.kind != MO_LIST) continue;
    auto known = fields(settingsToJson(d)); expect(known.count(o.key) == 1, "the key is a saved setting's name");
    PagerSettings s = d; int turns = o.kind == MO_FLAG ? 2 : o.n + 1;
    for (int k = 0; k < turns; k++) { std::string saved = menuOptNext(s, o); if (!valid(s, e)) { printf("%s: %s\n", o.key, e.c_str()); expect(false, "every value a press can give passes the page's rules"); }
      expect(fields(settingsToJson(s))[o.key] == saved, "what is saved is what the setting now is");
      expect(menuOptText(s, o).size() <= 38, "the line fits the menu"); }
    if (o.kind == MO_FLAG) expect(s.*o.flag == d.*o.flag, "two presses come back");
  }
  const int back[MG_COUNT] = {3, 2, 2, 2, 2, 2, 2, 2};                                       // plus: "Beacon contents...", Back, Close
  for (int g = 0; g < MG_COUNT; g++) expect(rows[g] > 0 && rows[g] + back[g] <= 11 && strlen(menuGroupTitle(g)) < 34, "each menu fits its eleven rows");
  { PagerSettings s; s.movingSec = 75; const MenuOpt *o = nullptr; for (auto &x : MENU_OPTS) if (!strcmp(x.key, "moving")) o = &x; expect(menuOptText(s, *o) == "While moving, every: 75 s", "an unlisted value is shown"); menuOptNext(s, *o); expect(s.movingSec == 90, "and a press goes up from it"); s.movingSec = 3600; menuOptNext(s, *o); expect(s.movingSec == 30, "from the top, round to the first"); }
  printf("all %d menu setting tests passed\n", n); return 0;
}
