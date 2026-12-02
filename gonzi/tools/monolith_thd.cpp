// monolith_thd.cpp - Monolith 1.0: distortion (THD of a 220 Hz sine at -14 dBFS) of every amp model across the Gain knob.
// Gonzi Audio, MIT.  g++ -O2 -std=c++17 -Iplugins/Monolith/src -Iframework gonzi/tools/monolith_thd.cpp -o .sdk-tools/monolith_thd
#include "fx_amp.h"
#include <cstdio>
#include <vector>
using namespace fx;
// THD of a 220 Hz sine at -14 dBFS peak (a firmly picked note on a DI) through each amp
static double thd(Amp& a, const AmpModel* m, float gain){
  float k[8]={gain,0.5f,0.5f,0.5f,0.5f,0.5f,0.3f,0.5f}; a.prepare(44100); a.set(m,k);
  const int N=44100; std::vector<float> x(N); for(int i=0;i<N;i++) x[i]=0.2f*std::sin(2*M_PI*220.5*i/44100.0);
  for(int o=0;o<N;o+=256) a.process(x.data()+o,std::min(256,N-o));
  double h[8]={0}; for(int k2=1;k2<=7;k2++){ double re=0,im=0; for(int i=N/2;i<N;i++){ double ph=2*M_PI*220.5*k2*i/44100.0; re+=x[i]*cos(ph); im+=x[i]*sin(ph);} h[k2]=std::sqrt(re*re+im*im); }
  double s=0; for(int k2=2;k2<=7;k2++) s+=h[k2]*h[k2]; return 100*std::sqrt(s)/h[1]; }
int main(){ for(int i=0;i<kNumAmps;i++){ Amp a; printf("%-16s",kAmps[i].name); for(float g: {0.2f,0.35f,0.5f,0.65f,0.8f,1.0f}) printf(" %5.1f%%",thd(a,&kAmps[i],g)); printf("\n"); } }
