// Wraps text for a font whose letters differ in width: breaks at the last space that fits, and in the middle of a word only when the word
// alone is wider than a line. Nothing typed is lost except the space at a break. Plain C++, tested in test/host/test_pixwrap.cpp.
#pragma once
#include <string>
#include <vector>

// width(s) = how many pixels the text s takes; most = the line's width.
template <class Width> inline std::vector<std::string> pixWrap(const std::string &text, int most, Width width) {
  std::vector<std::string> lines; size_t i = 0;
  while (i < text.size()) {
    size_t n = 1; while (i + n < text.size() && width(text.substr(i, n + 1)) <= most) n++;      // as many letters as fit, at least one
    if (i + n >= text.size()) { lines.push_back(text.substr(i)); break; }
    size_t space = text.rfind(' ', i + n);                                                      // the space just past the end counts too
    if (space != std::string::npos && space > i) { lines.push_back(text.substr(i, space - i)); i = space + 1; }
    else { lines.push_back(text.substr(i, n)); i += n; }
  }
  return lines;
}
