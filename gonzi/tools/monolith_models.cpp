// monolith_models.cpp - Monolith 1.0: every built-in model on a test guitar: level against the input, peak, desktop CPU,
// stability (NaN), and the cabinets' responses. Gonzi Audio, MIT.
//   g++ -O2 -std=c++17 -Iplugins/Monolith/src -Iframework gonzi/tools/monolith_models.cpp -o .sdk-tools/monolith_models && .sdk-tools/monolith_models
#include "fx_pedals.h"
#include "fx_amp.h"
#include "fx_cab.h"
#include "fx_time.h"
#include <chrono>
#include <cstdio>
#include <vector>
using namespace fx;
static std::vector<float> guitar(double sr, int secs){ // Karplus-Strong power chords, peaks about -12 dBFS
  std::vector<float> o((size_t)(sr*secs),0.f); uint32_t s=1;
  double notes[]={82.4,123.5,164.8, 110,164.8,220, 98,146.8,196, 73.4,110,146.8};
  for(int c=0;c<secs*2;c++){ int st=(int)(c*sr*0.5); for(int v=0;v<3;v++){ double f=notes[(c%4)*3+v]; int L=(int)(sr/f); std::vector<float> buf(L);
     for(auto&b:buf){ s=s*1664525u+1013904223u; b=((s>>9)/8388608.0f-1.0f)*0.12f; } { float mu=0; for(float b:buf) mu+=b; mu/=L; for(auto&b:buf) b-=mu; }
     int p=0; for(int i=st+v*120;i<(int)o.size() && i<st+(int)(sr*0.5)+v*120;i++){ float y=0.5f*(buf[p]+buf[(p+1)%L])*0.996f; buf[p]=y; p=(p+1)%L; o[i]+=2.0f*y; } } }
  return o; }
static double rms(const float* x,size_t n){ double e=0; for(size_t i=0;i<n;i++) e+=x[i]*x[i]; return std::sqrt(e/n); }
static double peak(const float* x,size_t n){ double p=0; for(size_t i=0;i<n;i++) p=std::max(p,(double)std::fabs(x[i])); return p; }
int main(){ const double sr=44100; auto in=guitar(sr,4); size_t N=in.size(); double rin=rms(in.data(),N);
  printf("input rms %.1f dBFS peak %.1f\n",20*log10(rin),20*log10(peak(in.data(),N)));
  std::vector<float> L(N),R(N);
  auto run=[&](const char* fam,const char* name,auto&& proc){ L=in; auto t0=std::chrono::steady_clock::now();
     for(size_t d=0;d<N;d+=256){ int n=(int)std::min<size_t>(256,N-d); proc(L.data()+d,R.data()+d,n);} 
     double us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-t0).count(); bool bad=false; for(float v:L) if(!std::isfinite(v)) bad=true;
     printf("%-6s %-16s rms %+5.1f dB (vs in)  peak %+5.1f dBFS  cpu %.2f %%%s\n",fam,name,20*log10(rms(L.data(),N)/rin+1e-12),20*log10(peak(L.data(),N)+1e-12),100*us/(N/sr*1e6),bad?"  NaN!":""); };
  for(int i=0;i<kNumOverdrives;i++){ DrivePedal p; p.prepare(sr); p.set(&kOverdrives[i],0.5f,0.5f,0.5f,0.0f,1.0f); run("Drive",kOverdrives[i].name,[&](float*l,float*,int n){p.process(l,n);}); }
  for(int i=0;i<kNumDists;i++){ DrivePedal p; p.prepare(sr); p.set(&kDists[i],0.5f,0.5f,0.5f,0.0f,1.0f); run("Dist",kDists[i].name,[&](float*l,float*,int n){p.process(l,n);}); }
  for(int i=0;i<kNumAmps;i++){ Amp a; a.prepare(sr); float k[8]={0.5f,0.5f,0.5f,0.5f,0.5f,0.5f,0.3f,0.5f}; a.set(&kAmps[i],k); run("Amp",kAmps[i].name,[&](float*l,float*,int n){a.process(l,n);}); }
  for(int i=0;i<kNumComps;i++){ Compressor c; c.prepare(sr); c.set(&kComps[i],0.5f,0.5f,0.5f,1.0f); run("Comp",kComps[i].name,[&](float*l,float*,int n){c.process(l,n);}); }
  for(int i=0;i<kNumWahs;i++){ Wah w; w.prepare(sr); w.set(&kWahs[i],0.5f,0.6f,0.5f,0.5f,1.0f); run("Wah",kWahs[i].name,[&](float*l,float*,int n){w.process(l,n);}); }
  for(int i=0;i<kNumMods;i++){ ModFx m; m.prepare(sr); m.set(&kMods[i],1.0f,0.6f,0.3f,0.5f); run("Mod",kMods[i].name,[&](float*l,float*r,int n){m.process(l,r,n);}); }
  for(int i=0;i<kNumEchoes;i++){ EchoFx e; e.prepare(sr); e.set(&kEchoes[i],0.35f,0.4f,0.6f,0.3f,0.3f); run("Delay",kEchoes[i].name,[&](float*l,float*r,int n){e.process(l,r,n);}); }
  for(int i=0;i<kNumVerbs;i++){ VerbFx v; v.prepare(sr); v.set(&kVerbs[i],2.0f,0.5f,0.3f,10.f,80.f,0.4f); std::vector<float> tmp(256); run("Verb",kVerbs[i].name,[&](float*l,float*r,int n){ std::copy(l,l+n,tmp.begin()); v.process(tmp.data(),l,r,n);}); }
  for(int i=0;i<kNumCabs;i++){ auto t0=std::chrono::steady_clock::now(); auto ir=makeCabIr(kCabs[i],0.3f,0.2f,sr); double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t0).count();
     // response check at a few frequencies via DFT of the IR
     printf("Cab    %-16s len %zu build %.0f ms  resp:",kCabs[i].name,ir.size(),ms);
     for(double f: {80.0,200.0,800.0,2000.0,4000.0,8000.0}){ double re=0,im=0; for(size_t k=0;k<ir.size();k++){ re+=ir[k]*cos(2*M_PI*f*k/sr); im-=ir[k]*sin(2*M_PI*f*k/sr);} printf(" %.0f:%+.0f",f,20*log10(std::sqrt(re*re+im*im))); } printf("\n"); }
}
