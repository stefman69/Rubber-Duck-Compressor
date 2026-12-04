#include "../DSP/Learn.h"
#include <iostream>
#include <stdexcept>
#include <memory>
using namespace mb4;
void check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
int main(){try{
 const std::array<double,3> orig{120,800,4000};
 for(double sr:{44100.,48000.,96000.,192000.}){
  auto p=std::make_unique<PeakProfile>();p->rate=sr;p->frames=32;p->main.assign(LearnBins,0);p->side.assign(LearnBins,0);
  // Broad shared low end, main slopes rather than having its own nearby maximum.
  for(int k=1;k<p->bins();++k){double f=p->hz(k);auto gaussian=[&](double h,double w){return std::exp(-.5*std::pow((f-h)/w,2));};
    p->main[k]=p->frames*(.70*gaussian(45,65)+1.*gaussian(241,10)+.45*gaussian(1700,26));
    p->side[k]=p->frames*(.63*gaussian(90,27)+1.*gaussian(241,10)+.45*gaussian(1700,26));}
  auto regions=conflictRegions(*p);Guess g;g.status=GuessStatus::Ready;g.transient=true;
  auto x=proposeCross(*p,g,orig,4);auto light=planFocus(*p,g,x,4),aggressive=light,heavy=light;adjustFocusStrength(light,Strength::Light);adjustFocusStrength(aggressive,Strength::Aggressive);adjustFocusStrength(heavy,Strength::Heavy);
  int b=-1,other=0;for(int k=0;k<4;++k){if(heavy[k].hz>60&&heavy[k].hz<120)b=k;else other+=heavy[k].hz>0;}
  check(b>=0&&other>=2,"wide bass and two independent other regions");auto f=heavy[b];check(f.width>=.30&&f.depth>40&&f.depth>aggressive[b].depth&&aggressive[b].depth>light[b].depth,"heavy learns a wider deeper valley");
  auto d=std::make_unique<LearnData>();for(auto& w:d->windows){w.focusPeak[b]=.35;w.mainPeak=.5;}g.bands[b].selected=true;g.bands[b].ratio=10;g.bands[b].threshold=-20;calibrateFocus(g,*d,heavy,4);check(g.bands[b].focus.width==f.width&&g.bands[b].focus.depth==f.depth,"second pass retains width and depth");
  double edge=f.hz*std::exp2(f.width*.4);double wide=shapedFocusResponse(edge,f.hz,f.q,f.width,-f.depth,sr),legacy=focusResponse(edge,f.hz,f.q,-f.depth,sr);check(wide<legacy-10&&wide<-f.depth*.75,"wider valley attenuates neighboring frequency");
  // Apply the learned plan to actual engine, isolate focused cut, measure at the edge.
  Engine e;e.reset(sr);Settings s;s.count=4;s.cross=x;auto& a=s.band[b];a.source=ExternalBand;a.focus=true;a.focusHz=f.hz;a.focusQ=f.q;a.focusWidth=f.width;a.focusDepth=f.depth;a.threshold=g.bands[b].threshold;a.ratio=g.bands[b].ratio;a.focusThreshold=a.threshold;a.focusRatio=a.ratio;a.knee=0;a.attack=1;a.release=100;a.range=0;e.set(s);double in=0,out=0;for(int i=0;i<sr*2;++i){double y=.2*std::sin(2*pi*edge*i/sr),sc=.5*std::sin(2*pi*f.hz*i/sr);auto v=e.tick(y,y,sc,sc,true);if(i>sr){in+=y*y;out+=v[0]*v[0];}}double actual=db(std::sqrt(out/in));check(actual<-30,"real learned wide bass attenuation");
  std::cout<<"PASS "<<sr<<" Hz: broad focus "<<f.hz<<" Hz; Aggressive "<<aggressive[b].depth<<" dB / "<<aggressive[b].width<<" oct; Heavy "<<f.depth<<" dB / "<<f.width<<" oct; measured edge at "<<edge<<" Hz "<<actual<<" dB\n";
 }
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
