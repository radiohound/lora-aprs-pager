// End-to-end check of 2400 EC against real speech: encode, send as packets (sliding order), damage/lose some, receive the way the firmware does, decode.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <vector>
#include <random>
extern "C" {
#include "codec2.h"
}
#include <array>
extern "C" void host_rand_reset(void);
#include "voicefill.h"
using namespace std;
struct Sim { vector<int16_t> out; int pk=0, dmg=0, lost=0, fixedPk=0, fixedFr=0, guessed=0, silent=0; };
static Sim run(const vector<int16_t>&pcm, double pLost, double pDmg, int mode, uint32_t seed, bool repair) {
  // mode 0: damage = a burst of up to 8 wire bits + 0..3 random; 1: damage only inside protected words (<=3 per word)
  mt19937 rng(seed); uniform_real_distribution<double> u(0,1);
  host_rand_reset(); CODEC2*enc=codec2_create(CODEC2_MODE_2400), *dec=codec2_create(CODEC2_MODE_2400);
  const int B = pcm.size()/960; vector<array<uint8_t,6>> F(B*6);
  for(int f=0;f<B*6;f++){ codec2_encode(enc,F[f].data(),(short*)&pcm[f*160]); }
  vector<uint8_t> okbuf(255*6); vector<array<uint8_t,6>> frbuf(255*6);
  vfill::EcRx rx; rx.fr=(uint8_t(*)[6])frbuf.data(); rx.ok=okbuf.data(); rx.maxFrames=255*6; rx.reset();
  Sim S; S.out.assign(B*960,0); int played=0;
  uint8_t cur[6][6]={{0}}, prev[6][6]={{0}};
  auto playReady=[&](bool end){ while(played<B && (played+1<=rx.maxSeq || end)){ for(int k=0;k<6;k++){ int16_t*o=&S.out[(played*6+k)*160]; rx.play(played*6+k,o,[&](const uint8_t*fr){codec2_decode(dec,o,(unsigned char*)fr);}); } played++; } };
  for(int p=0;p<=B;p++){
    if(p<B) for(int k=0;k<6;k++) memcpy(cur[k],F[p*6+k].data(),6); else memset(cur,0,sizeof cur);
    uint8_t fr6[6][6], two[2]={0,0}, pk[54]; for(int k=0;k<6;k++) memcpy(fr6[k],(k%2==0)?cur[k]:prev[k],6);
    vf::packPacket(pk,0x24,p,two,fr6); int len=53; if(p==B) pk[len++]=0x04; memcpy(prev,cur,sizeof prev); S.pk++;
    double r=u(rng);
    if(r<pLost){ S.lost++; if(p==B){} continue; }
    bool good=true;
    if(r<pLost+pDmg){ S.dmg++; good=false;
      if(mode==0){ int L=1+rng()%8, s=rng()%(424-L); for(int b=0;b<L;b++) pk[(s+b)/8]^=1<<((s+b)%8); int n=rng()%4; for(int i=0;i<n;i++){int w=rng()%424; pk[w/8]^=1<<(w%8);} }
      else { for(int wi=0;wi<8;wi++){ if(rng()%3) continue; int pos0=wi<2?wi*24:64+(wi-2)*24; int n=1+rng()%3; uint32_t m=0; while(__builtin_popcount(m)<n) m|=1u<<(rng()%24); for(int b=0;b<24;b++) if(m>>b&1){int w=vf::spread(pos0+b); pk[w/8]^=1<<(w%8);} } } }
    vf::Unpacked up; bool plain = good;
    if(good){ vf::unpackPacket(pk,len,up); rx.store(up,true); if(p==B){rx.ended=true; rx.total=B+1;} }
    else if(repair && vf::unpackPacket(pk,len,up) && up.hdrOk && up.hdrByte==0x24 && up.avgDist<=2.0f && up.seq<=p+20 && (int)up.seq==p) rx.store(up,false);
    (void)plain;
    playReady(false);
  }
  rx.ended=true; rx.total=B+1; playReady(true);
  if(getenv("DBG")){ int bad=0; for(int f=0;f<B*6;f++) if(memcmp(rx.fr[f],F[f].data(),6)||!rx.ok[f]){ if(bad++<5) printf("frame %d ok=%d sent %02x%02x%02x%02x%02x%02x got %02x%02x%02x%02x%02x%02x\n",f,rx.ok[f],F[f][0],F[f][1],F[f][2],F[f][3],F[f][4],F[f][5],rx.fr[f][0],rx.fr[f][1],rx.fr[f][2],rx.fr[f][3],rx.fr[f][4],rx.fr[f][5]); } printf("frames differing: %d\n",bad); }
  S.fixedPk=rx.fixedPk; S.fixedFr=rx.fixedFr; S.guessed=rx.guessed; S.silent=rx.silent;
  codec2_destroy(enc); codec2_destroy(dec); return S;
}
static double snr(const vector<int16_t>&a,const vector<int16_t>&b){ double s=0,e=0; for(size_t i=0;i<a.size();i++){ s+=(double)a[i]*a[i]; double d=a[i]-b[i]; e+=d*d; } return 10*log10(s/(e+1)); }
int main(int argc,char**argv){
  FILE*f=fopen(argv[1],"rb"); vector<int16_t> pcm; short b[4096]; size_t n; while((n=fread(b,2,4096,f))>0) pcm.insert(pcm.end(),b,b+n); fclose(f);
  pcm.resize(pcm.size()/960*960); printf("speech: %.1f s, %zu blocks\n", pcm.size()/8000.0, pcm.size()/960);
  Sim clean=run(pcm,0,0,0,1,true);
  // reference: direct decode of the same frames
  { host_rand_reset(); CODEC2*enc=codec2_create(CODEC2_MODE_2400),*dec=codec2_create(CODEC2_MODE_2400); vector<int16_t> ref(pcm.size()); for(size_t i=0;i<pcm.size()/160;i++){ uint8_t fr[6]; codec2_encode(enc,fr,(short*)&pcm[i*160]); codec2_decode(dec,&ref[i*160],fr);} 
    { size_t d=0; while(d<ref.size()&&ref[d]==clean.out[d]) d++; printf("first difference at sample %zu (frame %zu), guessed %d silent %d\n", d, d/160, clean.guessed, clean.silent); }
    printf("no loss: output identical to a direct decode: %s (packets %d)\n", ref==clean.out?"YES":"NO", clean.pk); }
  // damage only inside the protected words, up to 3 bits per word: must decode exactly the same
  Sim d1=run(pcm,0,1.0,1,2,true); printf("every packet damaged in its protected words (<=3 bits/word): identical to clean: %s; repaired %d of %d packets\n", d1.out==clean.out?"YES":"NO", d1.fixedPk, d1.dmg);
  printf("\n loss%%  dmg%%  repair | lostpk dmgpk fixedpk | frames guessed silent | SNR vs clean (dB)\n");
  for(double pl: {0.02,0.05,0.10}) for(double pd: {0.0,0.05,0.10}) for(int rep=1;rep>=0;rep--){ if(pd==0&&rep==0) continue; double sn=0; int lp=0,dp=0,fp=0,g=0,si=0; for(int sd=1;sd<=6;sd++){ Sim s=run(pcm,pl,pd,0,sd,rep); sn+=snr(clean.out,s.out); lp+=s.lost; dp+=s.dmg; fp+=s.fixedPk; g+=s.guessed; si+=s.silent; }
    printf(" %4.0f  %4.0f   %s   | %5d %5d %6d | %6d %6d | %6.2f\n",pl*100,pd*100,rep?"yes":"no ",lp,dp,fp,g,si,sn/6); }
  return 0; }
