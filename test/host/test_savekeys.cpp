// Every setting the phone page sends must also be written to the pager's flash (saveSettings in src/app/app.cpp), or it is lost at the next restart.
// This reads the source and checks it. Run from the repository's top folder.
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <set>
#include "settings_core.h"
int main() {
  std::ifstream f("src/app/app.cpp"); if (!f) { printf("FAIL: cannot read src/app/app.cpp (run from the top folder)\n"); return 1; }
  std::stringstream ss; ss << f.rdbuf(); std::string src = ss.str();
  size_t a = src.find("static void saveSettings"), b = src.find("static PagerSettings loadSettings", a);
  if (a == std::string::npos || b == std::string::npos) { printf("FAIL: saveSettings not found\n"); return 1; }
  std::string body = src.substr(a, b - a);
  std::string json = settingsToJson(PagerSettings()); std::set<std::string> keys;
  for (size_t i = 0; i + 1 < json.size(); i++) if (json[i] == '"') { size_t j = json.find('"', i + 1); if (j == std::string::npos) break; if (j + 1 < json.size() && json[j + 1] == ':') keys.insert(json.substr(i + 1, j - i - 1)); i = j; }
  int missing = 0;
  for (auto &k : keys) if (body.find("putString(\"" + k + "\"") == std::string::npos) { printf("FAIL: setting \"%s\" is sent to the phone page but never saved to flash\n", k.c_str()); missing++; }
  if (keys.size() < 30) { printf("FAIL: only %zu settings found: the check itself is broken\n", keys.size()); return 1; }
  if (!missing) printf("all %zu settings are saved to flash\n", keys.size());
  return missing ? 1 : 0;
}
