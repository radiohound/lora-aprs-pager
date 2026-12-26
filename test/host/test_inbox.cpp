#include <stdio.h>
#include <string>
#include "inbox.h"
static int bad = 0, n = 0;
static void expect(bool ok, const char *what) { n++; if (!ok) { bad++; printf("FAIL: %s\n", what); } }
static std::string cmd(msg::Messenger &M, ibx::Feed &f, const std::string &s, bool may = true) { return ibx::command(M, f, (const uint8_t *)s.data(), s.size(), 1000, 500, may); }
int main() {
  msg::Messenger M; M.setCall("N0CALL-4"); ibx::Feed f; std::string out;
  expect(!f.next(M, out), "nothing is told before the phone asks");
  const std::string in = "N0CALL-7>APRS::N0CALL-4 :hi\there{3";
  M.onRx(msg::parse(in.c_str(), in.size()), 10, 400, -50);
  cmd(M, f, "I");
  expect(f.next(M, out) && out == "1\t6\t0\t400\t3\tN0CALL-7\thi here", "the stored message, without its tab");
  expect(f.next(M, out) && out.rfind("1\t", 0) == 0, "given again until it went");
  f.told();
  expect(f.next(M, out) && out.empty(), "then the end of the list");
  f.told();
  expect(!f.next(M, out), "and quiet");
  cmd(M, f, "ON0CALL-7");
  expect(f.next(M, out) && out.find("\t2\t400\t") != std::string::npos, "read on the phone: told again");
  f.told();
  expect(cmd(M, f, "Nab\tN0CALL-7\ton my way") == "ab\t2\t", "a message handed over");
  expect(f.next(M, out) && out.rfind("2\t0\t3\t500\t", 0) == 0, "and listed as queued, mine");
  f.told();
  msg::TxItem it; expect(M.nextTx(20000, it) && it.isAck, "the radio acks what it got"); M.txDone(true, 20000);
  expect(M.nextTx(30000, it) && it.seq == 2, "and sends the phone's"); M.txDone(true, 30000);
  expect(f.next(M, out) && out.rfind("2\t1\t", 0) == 0, "waiting for its ack");
  f.told();
  const std::string number = M.m.back().id;
  cmd(M, f, "KN0CALL-7\t" + number + "\t1");
  expect(M.m.back().state == msg::S_ACKED && f.next(M, out) && out.rfind("2\t2\t", 0) == 0, "an ack from the internet settles it");
  f.told();
  cmd(M, f, "A2"); expect(M.m.back().state == msg::S_ACKED, "a delivered one is not sent again");
  expect(cmd(M, f, "Ncd\tN0CALL-7\thello", false) == "cd\t0\tApps may transmit is Nothing", "not when apps may not transmit");
  expect(cmd(M, f, "Nef\tnobody\thello").rfind("ef\t0\t", 0) == 0, "nor to no call sign");
  cmd(M, f, "DN0CALL-7"); expect(M.m.empty(), "deleted");
  cmd(M, f, ""); cmd(M, f, "N"); cmd(M, f, "K\t"); expect(M.m.empty(), "rubbish does nothing");
  // an app that acks by itself: the radio leaves it to that app
  msg::Messenger R; R.setCall("N0CALL-4"); ibx::Feed g; const std::string got = "N0CALL-7>APRS::N0CALL-4 :yo{9";
  R.onRx(msg::parse(got.c_str(), got.size()), 10, 400, -50);
  auto app = [&](const std::string &s) { g.fromApp(R, s.c_str(), s.size()); };
  app("N0CALL-4>APLABS::N0CALL-7 :hello{P1"); app("N0CALL-4>APLABS::N0CALL-7 :ack77");
  expect(!g.leaveAcks(), "a message, or an ack of something the radio never got, changes nothing");
  app("N0CALL-4>APLABS::N0CALL-7 :ack9"); expect(g.leaveAcks(), "the app acked what the radio got");
  g.start(); expect(!g.leaveAcks(), "an app that takes the inbox leaves it to the radio");
  g.stop(); expect(!g.leaveAcks(), "gone with the phone");
  printf("inbox: %d checks, %d failures\n", n, bad);
  return bad ? 1 : 0;
}
