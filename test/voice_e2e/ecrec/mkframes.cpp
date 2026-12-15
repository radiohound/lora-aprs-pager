// Test helper: makes a fake recording (the lines a device would print) from speech, with some packets lost: mkframes speech.raw lostPercent > log.txt
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <random>
#include <array>
extern "C" {
#include "codec2.h"
}
using namespace std;
int main(int argc,char**argv){ FILE*f=fopen(argv[1],"rb"); vector<int16_t> p; short b[4096]; size_t n; while((n=fread(b,2,4096,f))>0) p.insert(p.end(),b,b+n); fclose(f);
  double pl=atof(argv[2])/100; const int B=p.size()/960; CODEC2*e=codec2_create(CODEC2_MODE_2400); vector<array<uint8_t,6>> F; for(int i=0;i<B*6;i++){ array<uint8_t,6> a; codec2_encode(e,a.data(),&p[i*160]); F.push_back(a); }
  mt19937 rng(5); uniform_real_distribution<double> u(0,1); vector<int> st(B+1); for(int i=0;i<=B;i++) st[i]=(u(rng)<pl)?0:1;
  printf("12:00:00 voice: ecrec begin packets %d from TEST at 1 ms\n",B+1);
  for(int i=0;i<=B;i++){ if(st[i]) printf("12:00:00 voice: ecrec pk %d 1 %d %.1f\n",i,-90-(int)(rng()%12),-3.0+(rng()%80)/10.0); else printf("12:00:00 voice: ecrec pk %d 0\n",i); }
  for(int bl=0;bl<B;bl++){ char ok[7]; for(int k=0;k<6;k++){ int pk=(k%2==0)?bl:bl+1; ok[k]='0'+(st[pk]?1:0); } ok[6]=0; printf("12:00:00 voice: ecrec blk %d %s ",bl,ok); for(int k=0;k<6;k++) for(int j=0;j<6;j++) printf("%02x",(ok[k]=='1')?F[bl*6+k][j]:0); printf("\n"); }
  printf("12:00:00 voice: ecrec end\n"); return 0; }
