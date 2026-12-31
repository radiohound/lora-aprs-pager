// Talking in neural voice. The library encodes on both cores while the button is held; packets go out as soon as their frames are ready,
// except that the newest TRIM frames are held back, since they may turn out to be the button being let go. Packets as the Pi's.
#pragma once
namespace ntx {
static const int MAXF = 1500, FRAMES = 8, TRIM = 5, TAIL = 3, BLOCK = NV_FRAME_SAMPLES;
static const uint8_t PROT[vf::PROT_BITS] = NV_PROTECT_BITS;
static uint8_t (*frame)[NV_FRAME_BYTES] = nullptr;
static volatile int n = 0;                                       // frames encoded
static void got(const uint8_t f[NV_FRAME_BYTES], void *) { if (n < MAXF) { memcpy(frame[n], f, NV_FRAME_BYTES); __sync_synchronize(); n = n + 1; } }
static NvEncoderStream enc;
}
static void ntxTransmit() {
  using namespace ntx;
  if (!nrxReady) return;
  if (!frame) frame = (uint8_t (*)[NV_FRAME_BYTES])ps_malloc(MAXF * NV_FRAME_BYTES);
  vsR->standby();
  if (!frame || vsR->scanChannel() == RADIOLIB_LORA_DETECTED) { vsNote("Channel busy"); vsR->startReceive(); return; }
  nrx::dec.end();                                                // half duplex: the encoder needs the decoder's memory
  auto back = [&]() { enc.end(); if (!nrx::startDecoder()) { nrxReady = false; Serial.println("neural: the decoder could not restart"); } vsMode_(0); vsFlag = false; vsR->startReceive(); };
  n = 0;
  if (!enc.begin(got)) { vsNote("No memory to talk"); Serial.printf("neural: the encoder could not start, free internal %u, largest %u\n", (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)); back(); return; }
  if (!vs.micStart()) { vsNote("Microphone failed"); back(); return; }
  const bool ec = vsMode == vl::MODE_NEURAL_EC; const int cl = min<int>(strlen(vsMe), 9);
  vsMode_(1); vsUi.traceN = 0; vsUi.traceMic = true; vsUi.haveReport = false; vsFlag = false;
  int16_t blk[256], pcm[BLOCK + 256]; int have = 0, dropped = 0, blocks = 0; long peak = 0;
  uint8_t pk[64], slow[vl::SLOW_BLOCK]; int seq = 0; bool busy = false, started = false; uint32_t next = 0; const uint32_t t0 = millis();
  int lateMax = 0, lateN = 0; uint32_t readAt = 0, readGap = 0, airMax = 0;    // timing, for the log
  int total = -1; uint8_t silence[NV_FRAME_BYTES] = {0};          // total: frames to send, known once the button is let go
  auto air = [&](int len) { const uint32_t a = millis(); if (busy && !vsWaitTx(400)) busy = false; busy = vs.sendStart(pk, len); airMax = max<uint32_t>(airMax, millis() - a); };
  // The next packet, when its frames are ready and its time has come. false: there is nothing more to send.
  auto step = [&]() -> bool {
    if (!started) {                                              // nothing goes out until there is half a second of speech: a tap sends nothing
      if (total < 0 ? n < 25 + TRIM : total == 0) return total < 0;
      int m = vl::putHeader(pk, vl::K_CFG, vsMode, 0); pk[m++] = (uint8_t)vsSf; pk[m++] = ec ? vl::CFG_SLOW : 0; pk[m++] = (uint8_t)vsMode;
      memcpy(pk + m, vsMe, cl); air(m + cl); started = true; next = millis() + 120; return true;
    }
    const int per = ec ? vf::FRAMES_PER_PACKET : FRAMES;
    const int packets = total < 0 ? 1 << 20 : ec ? (total + TAIL + per - 1) / per + 1 : (total + TAIL + per - 1) / per;
    if (seq >= packets) return false;
    if (total < 0 && n < (seq + 1) * per + TRIM) return true;
    if ((int32_t)(millis() - next) < 0) return true;
    auto frameAt = [&](int i) -> const uint8_t * { return (total < 0 || i < total) ? frame[i] : silence; };
    int len;
    if (ec) {                                                    // the even frames of block seq and the odd ones of the block before
      static const uint8_t none[NV_FRAME_BYTES] = {0};
      uint8_t six[vf::FRAMES_PER_PACKET][vf::FRAME_BYTES], two[2];
      for (int k = 0; k < per; k++) { const int b = vf::frameBlock(seq, k); memcpy(six[k], (b < 0 || b >= packets - 1) ? none : frameAt(b * per + k), NV_FRAME_BYTES); }
      if (seq % vl::SLOW_CYCLE == 0) { double la = 0, lo = 0; const bool fix = vs.myPos && vs.myPos(&la, &lo); vl::slowBlock(slow, vsMe, vsPeer, fix, la, lo, vsHaveRx, vsRxRssiLast, vsRxSnrLast); }
      vl::slowBytes(slow, seq, two);
      vf::packPacket(pk, (uint8_t)((vl::K_VOICE << 4) | vsMode), (uint16_t)seq, two, six, PROT); len = vf::PACKET_BYTES;
      if (seq == packets - 1) pk[len++] = vl::EOT_BYTE;
    } else {
      len = vl::putHeader(pk, vl::K_VOICE, vsMode, (uint16_t)seq);
      for (int j = 0; j < per; j++, len += NV_FRAME_BYTES) memcpy(pk + len, frameAt(seq * per + j), NV_FRAME_BYTES);
    }
    const int late = (int32_t)(millis() - next), ms = vl::packetMs(vsMode);
    lateMax = max(lateMax, late); lateN += late > 30;
    next = millis() - min(late, ec ? 15 : 30) + ms;              // after a hold-up, catch up gently
    air(len); seq++; return true;
  };
  while (vs.pttHeld() && vs.sessionOn() && !vs.endRequested() && n < MAXF - 50) {
    if (!vs.micBlock(blk)) break;
    { const uint32_t now = millis(); if (readAt) readGap = max(readGap, now - readAt); readAt = now; }
    long bp = 0;
    for (int i = 0; i < 256; i++) { const int v = constrain((int)(blk[i] * vsTxGain), -32767, 32767); pcm[have + i] = v; bp = max<long>(bp, abs(v)); }
    have += 256; peak = max(peak, bp);
    vsUi.micPct = bp > 0 ? constrain((int)((20.0f * log10f(bp / 32768.0f) + 60.0f) * 100.0f / 60.0f), 0, 100) : 0;
    if (++blocks % 10 == 0) vsTrace(vsUi.micPct);
    while (have >= BLOCK) { if (!enc.write(pcm)) dropped++; have -= BLOCK; memmove(pcm, pcm + BLOCK, have * 2); }
    step();
    if (busy && vsFlag) { vsFlag = false; vsR->finishTransmit(); busy = false; }
    vsUi.talkedMs = millis() - t0; vs.service();
  }
  const uint32_t held = millis() - t0, heard = blocks * 16u;
  vs.micStop();
  const uint32_t released = millis();
  enc.flush();
  const int spoken = max(0, n - TRIM);
  memset(pcm, 0, sizeof pcm); for (int i = 0; i < 8; i++) enc.write(pcm, 200);
  enc.flush(); if (n > 0) memcpy(silence, frame[n - 1], NV_FRAME_BYTES);       // what silence encodes to, to fill up the last packet
  total = (spoken < 25 && !started) ? 0 : spoken;
  while (step() && vs.sessionOn()) { if (busy && vsFlag) { vsFlag = false; vsR->finishTransmit(); busy = false; } delay(2); }
  if (busy) vsWaitTx(400);
  if (started) {
    int m = vl::putHeader(pk, vl::K_END, vsMode, 0); pk[m++] = (uint8_t)seq; pk[m++] = (uint8_t)(seq >> 8); memcpy(pk + m, vsMe, cl); vs.sendBlocking(pk, m + cl);
  }
  Serial.printf("neural: sent %d packets, %.1f s of speech, microphone peak %ld, %d blocks the encoder was too busy for, finished %lu ms after release\n", seq, spoken * 0.02f, peak, dropped, (unsigned long)(millis() - released));
  Serial.printf("neural: timing: microphone %lu ms of sound in %lu ms held, longest wait between reads %lu ms; packets latest %d ms, %d more than 30 ms late; longest hold-up handing one to the radio %lu ms\n",
                (unsigned long)heard, (unsigned long)held, (unsigned long)readGap, lateMax, lateN, (unsigned long)airMax);
  back();
  if (started) vsAwaitReport();
}
