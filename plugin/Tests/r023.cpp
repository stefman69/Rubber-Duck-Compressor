#include "../DSP/Learn.h"
#include "../DSP/AutoLearn.h"
#include "../UI/Branding.h"
#include <iostream>
#include <memory>
#include <stdexcept>
using namespace mb4;
void check(bool v,const char* m){if(!v)throw std::runtime_error(m);}
// Alternating bass center moves through 60-125 Hz, with a taller, steady
// 241 Hz peak. Frame-wise shared energy captures that moving conflict.
PeakProfile frames(double sr,bool simultaneous=true){
  PeakProfile p;auto m=std::make_unique<std::array<float,LearnBins>>(),s=std::make_unique<std::array<float,LearnBins>>();
  for(int n=0;n<80;++n){double center=60.+65.*(.5+.5*std::sin(2*pi*n/19.));
    for(int k=0;k<LearnBins;++k){const double hz=k*sr/LearnFFTSize;auto bell=[&](double f,double width){return std::exp(-.5*std::pow((hz-f)/width,2));};
      const double bass=bell(center,std::max(7.,sr/LearnFFTSize*.8));const double other=bell(241,std::max(7.,sr/LearnFFTSize*.8));
      const double a=simultaneous||n%2==0?.17:0.,b=simultaneous||n%2==1?.27:0.;
      (*m)[k]=float(10*std::log10(1e-16+a*bass+other));(*s)[k]=float(10*std::log10(1e-16+b*bass+other));}
    p.add(*m,*s,sr);
  }return p;
}
struct Capture{LearnData data;PeakProfile profile;};
std::unique_ptr<Capture> captureAudio(const std::array<double,3>& cross,const FocusPlan& plan={}){
  constexpr double sr=48000.;auto c=std::make_unique<Capture>();auto l=std::make_unique<Learner>();auto fr=std::make_unique<SpectrumFrame>();auto fft=std::make_unique<LongSpectrum>();fr->rate=sr;fr->routeGeneration=fr->resetGeneration=1;
  const auto tok=l->start(cross,plan);Engine e;e.reset(sr);Settings s;s.count=4;s.cross=cross;
  for(int b=0;b<4;++b)if(plan[b].hz>0){s.band[b].focus=true;s.band[b].source=ExternalBand;s.band[b].focusHz=plan[b].hz;s.band[b].focusQ=plan[b].q;}e.set(s);
  int pos=0;double phase=0;for(int i=0;i<int(sr*8.05);++i){double t=i/sr;double hz=92.+32.*std::sin(2*pi*t*.73);phase+=2*pi*hz/sr;
    const double main=.18*std::sin(phase)+.28*std::sin(2*pi*241*t);const double side=.22*std::sin(phase)+.32*std::sin(2*pi*241*t);
    if(i%64==0)l->beginBlock(sr,cross,true,tok);AnalysisSample a;e.tick(main,main,side,side,true,&a);l->push(a);fr->l[pos]=fr->r[pos]=float(main);fr->sl[pos]=fr->sr[pos]=float(side);
    if(++pos==FFTSize){pos=0;++fr->sequence;if(fft->append(*fr,false))c->profile.add(fft->main(),fft->side(),sr);}}
  check(l->take(c->data),"actual capture complete");return c;
}
int main(){try{
  const std::array<double,3> orig{251,357,2200};Guess g;g.status=GuessStatus::Ready;
  for(double sr:{44100.,48000.,96000.,192000.}){
    auto p=frames(sr);auto regions=conflictRegions(p);auto x=proposeCross(p,g,orig,4);auto plan=planFocus(p,g,x,4);adjustFocusStrength(plan,Strength::Heavy);int bass=-1,mid=-1;for(int b=0;b<4;++b){if(plan[b].hz>60&&plan[b].hz<125)bass=b;if(plan[b].hz>210&&plan[b].hz<270)mid=b;}
    check(bass>=0&&mid>=0&&bass!=mid,"drifting bass and taller peak get independent targets");const auto f=plan[bass];check(f.moving&&f.width>.5&&f.depth>=40,"moving bass gets broad deep valley");
    for(int b:{bass,mid})for(int i:boundaryIndices(4))if(i>=0)check(std::abs(std::log2(plan[b].hz/x[i]))>.12,"learned center clear of crossover");
    for(double hz:{65.,120.})check(shapedFocusResponse(hz,f.hz,f.q,f.width,-f.depth,sr)<-20,"both ends of drift attenuated");
    auto alternate=frames(sr,false);for(auto c:conflictRegions(alternate))check(!c.moving,"non-simultaneous bass cannot create temporal zone");
    std::cout<<"PASS "<<sr<<" Hz moving conflict center "<<f.hz<<" / "<<plan[mid].hz<<" Hz, width "<<f.width<<" oct, depth "<<f.depth<<" dB, boundaries "<<x[0]<<" / "<<x[1]<<" / "<<x[2]<<'\n';
  }
  {auto first=captureAudio(orig);g=recommend(first->data,&first->profile,orig,4);check(g.status==GuessStatus::Ready,"first audio recommendation");auto x=proposeCross(first->profile,g,orig,4);auto plan=planFocus(first->profile,g,x,4);adjustFocusStrength(plan,Strength::Heavy);auto second=captureAudio(x,plan);g=recommend(second->data,&first->profile,x,4);adjustStrength(g,Strength::Heavy);calibrateFocus(g,second->data,plan,4);
        int bass=-1,mid=-1;for(int b=0;b<4;++b){auto f=g.bands[b].focus;if(f.hz>60&&f.hz<125)bass=b;if(f.hz>210&&f.hz<270)mid=b;}
    check(bass>=0&&mid>=0&&bass!=mid,"full two-pass drifting audio preserves both foci");auto f=g.bands[bass].focus;check(f.width>.5&&f.depth>=40,"learned drift width and strength survive calibration");
    for(double hz:{65.,120.}){Engine e;e.reset(48000);Settings s;s.count=4;s.cross=x;auto& a=s.band[bass];a.source=ExternalBand;a.focus=true;a.focusHz=f.hz;a.focusQ=f.q;a.focusWidth=f.width;a.focusDepth=f.depth;a.threshold=g.bands[bass].threshold;a.ratio=g.bands[bass].ratio;a.focusThreshold=a.threshold;a.focusRatio=a.ratio;a.knee=0;a.attack=2;a.release=100;a.range=0;e.set(s);double in=0,out=0;for(int i=0;i<72000;++i){double y=.2*std::sin(2*pi*hz*i/48000),sc=.22*std::sin(2*pi*hz*i/48000);auto v=e.tick(y,y,sc,sc,true);if(i>36000){in+=y*y;out+=v[0]*v[0];}}double cut=db(std::sqrt(out/in));check(cut<-20,"learned focus independently attenuates drift endpoints");std::cout<<"PASS actual two-pass drift center "<<f.hz<<" Hz / "<<g.bands[mid].focus.hz<<" Hz; trigger "<<hz<<" Hz, measured "<<cut<<" dB\n";}
  }
  using namespace mb4ui;check(waterPosition(-45)>spectrumPosition(-45)&&triggerPosition(0)<waterPosition(0),"water taller than old scale and inverse trigger");for(int i=-120;i<12;++i)check(waterPosition(i+1)>=waterPosition(i),"monotonic water scale");check(duckAnchor(100,100,200,14)==117&&duckAnchor(200,100,200,14)==183,"sprite stays inside band at either edge");check(duckAnchor(100,100,110,14)==105,"narrow band center fallback");std::cout<<"PASS water mapping and duck anchor\n";
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
