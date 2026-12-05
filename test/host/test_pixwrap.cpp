#include <assert.h>
#include <stdio.h>
#include "pixwrap.h"

int main() {
  auto w = [](const std::string &s) { return (int)s.size() * 10; };          // every letter 10 pixels
  auto a = pixWrap("can you hear this", 100, w);
  assert(a.size() == 2 && a[0] == "can you" && a[1] == "hear this");
  auto b = pixWrap("abcdefghijklmno", 100, w);                               // one long word is cut
  assert(b.size() == 2 && b[0] == "abcdefghij" && b[1] == "klmno");
  auto c = pixWrap("abcdefghij klm", 100, w);                                // a word that just fits stays whole
  assert(c.size() == 2 && c[0] == "abcdefghij" && c[1] == "klm");
  assert(pixWrap("", 100, w).empty());
  auto d = pixWrap("hi _", 100, w); assert(d.size() == 1 && d[0] == "hi _");   // a typed space before the cursor is kept
  auto e = pixWrap("abc", 5, w); assert(e.size() == 3);                      // narrower than a letter: still moves on
  puts("pixwrap ok");
}
