// monolith_calib_circuits.cpp - Monolith 1.3: level calibration of the simulated-circuit drive models: prints the
// trimDb / lvl0 / lvl1 that put each at +2 dB over the test guitar at noon and keep it steady over the Drive knob,
// plus the THD-ish "how much it clips" figure (crest factor drop). Gonzi Audio, MIT.
//   g++ -O2 -std=c++17 -Iplugins/Monolith/src -Iframework gonzi/tools/monolith_calib_circuits.cpp -o .sdk-tools/calib_circ
#include "fx_pedals.h"
#include <cstdio>
#include <vector>
using namespace fx;
static std::vector<float> guitar(double sr, int secs){
  std::vector<float> o((size_t)(sr*secs),0.f); uint32_t s=1;
  double notes[]={82.4,123.5,164.8, 110,164.8,220, 98,146.8,196, 73.4,110,146.8};
  for(int c=0;c<secs*2;c++){ int st=(int)(c*sr*0.5); for(int v=0;v<3;v++){ double f=notes[(c%4)*3+v]; int L=(int)(sr/f); std::vector<float> buf(L);
     for(auto&b:buf){ s=s*1664525u+1013904223u; b=((s>>9)/8388608.0f-1.0f)*0.12f; } { float mu=0; for(float b:buf) mu+=b; mu/=L; for(auto&b:buf) b-=mu; }
     int p=0; for(int i=st+v*120;i<(int)o.size() && i<st+(int)(sr*0.5)+v*120;i++){ float y=0.5f*(buf[p]+buf[(p+1)%L])*0.996f; buf[p]=y; p=(p+1)%L; o[i]+=2.0f*y; } } }
  return o; }
static double rmsdb(const std::vector<float>& x){ double e=0; for(float v:x) e+=v*v; return 10*log10(e/x.size()+1e-30); }
static double crest(const std::vector<float>& x){ double e=0,p=0; for(float v:x){ e+=v*v; p=std::max(p,(double)std::fabs(v)); } return 20*log10(p/std::sqrt(e/x.size())); }
int main(){ const double sr=44100; auto in=guitar(sr,4); double rin=rmsdb(in);
  auto measure=[&](DriveModel m,float d,double* cr){ m.trimDb=0; m.lvl0=m.lvl1=0; DrivePedal p; p.prepare(sr); if(m.circuit==kCircParen) p.set(&m,d,0.5f,0.0f,0.6f,0.0f); else p.set(&m,d,0.5f,0.5f,0.f,1.f);   auto x=in;   // Brackets: 1N4148, no octave, no boost
     for(size_t i=0;i<x.size();i+=256) p.process(x.data()+i,(int)std::min<size_t>(256,x.size()-i)); if(cr)*cr=crest(x); return rmsdb(x)-rin; };
  auto go=[&](const DriveModel* tab,int n){ for(int i=0;i<n;i++){ if(tab[i].circuit==kCircNone) continue; double c0,c5,c1;
     double r0=measure(tab[i],0.f,&c0), r5=measure(tab[i],.5f,&c5), r1=measure(tab[i],1.f,&c1);
     printf("%-16s trim %+.1f  lvl0 %+.1f  lvl1 %+.1f   crest in %.1f -> d0 %.1f d.5 %.1f d1 %.1f\n",tab[i].name,2.0-r5,r5-r0,r5-r1,crest(in),c0,c5,c1); } };
  go(kOverdrives,kNumOverdrives); go(kDists,kNumDists); }
