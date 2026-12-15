// Turns a 2400 EC recording (the "voice: ecrec blk" lines a device prints after a transmission) into 16-bit 8 kHz speech with the same fill rules the device uses.
// Usage: ecplay frames.txt out.wav     frames.txt lines: "<blockNo> <6 digits ok: 0 missing, 1 clean, 2 repaired> <72 hex digits, 6 frames>"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <array>
#include <string>
extern "C" {
#include "codec2.h"
}
extern "C" void host_rand_reset(void);
#include "voicefill.h"
using namespace std;
static void wav(const char*fn,const vector<int16_t>&d){ FILE*f=fopen(fn,"wb"); uint32_t n=d.size()*2, r=8000, br=16000, v; uint16_t h; fwrite("RIFF",1,4,f); v=36+n; fwrite(&v,4,1,f); fwrite("WAVEfmt ",1,8,f); v=16; fwrite(&v,4,1,f); h=1; fwrite(&h,2,1,f); fwrite(&h,2,1,f); fwrite(&r,4,1,f); fwrite(&br,4,1,f); h=2; fwrite(&h,2,1,f); h=16; fwrite(&h,2,1,f); fwrite("data",1,4,f); fwrite(&n,4,1,f); fwrite(d.data(),2,d.size(),f); fclose(f); }
int main(int argc,char**argv){
  if(argc<3){ fprintf(stderr,"usage: ecplay frames.txt out.wav\n"); return 1; }
  FILE*in=fopen(argv[1],"r"); if(!in){ perror("open"); return 1; }
  vector<array<uint8_t,6>> fr(255*6); vector<uint8_t> ok(255*6,0); int blocks=0; char okS[16], hex[200]; int b;
  while(fscanf(in,"%d %15s %199s",&b,okS,hex)==3){ if(b<0||b>=254||strlen(okS)!=6||strlen(hex)!=72) continue; for(int k=0;k<6;k++){ ok[b*6+k]=okS[k]-'0'; for(int j=0;j<6;j++){ unsigned v; sscanf(hex+(k*6+j)*2,"%2x",&v); fr[b*6+k][j]=v; } } if(b+1>blocks) blocks=b+1; }
  fclose(in);
  host_rand_reset(); CODEC2*dec=codec2_create(CODEC2_MODE_2400);
  vector<uint8_t> okb(ok); vector<array<uint8_t,6>> frb(fr);
  vfill::EcRx rx; rx.fr=(uint8_t(*)[6])frb.data(); rx.ok=okb.data(); rx.maxFrames=255*6; rx.reset();
  memcpy(rx.fr,fr.data(),fr.size()*6); memcpy(rx.ok,ok.data(),ok.size());
  rx.maxSeq=blocks; rx.ended=true; rx.total=blocks+1;
  vector<int16_t> out(blocks*960,0);
  for(int f=0;f<blocks*6;f++){ int16_t*o=&out[f*160]; rx.play(f,o,[&](const uint8_t*x){ codec2_decode(dec,o,(unsigned char*)x); }); }
  wav(argv[2],out); printf("%d blocks (%.1f s), guessed %d, silent %d\n",blocks,blocks*0.12,rx.guessed,rx.silent);
  return 0; }
