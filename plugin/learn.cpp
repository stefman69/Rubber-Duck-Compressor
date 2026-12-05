#include <memory>
#include "../DSP/Learn.h"
#include <iostream>
#include <stdexcept>
using namespace mb4;
void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
struct Capture { LearnData data; PeakProfile profile; };
Capture record(double sr,bool transient,double second,bool overlap=true,bool connected=true){
  Engine e;e.reset(sr);Settings s;e.set(s);auto learnerStorage=std::make_unique<Learner>();auto& learner=*learnerStorage;learner.start();auto fftStorage=std::make_unique<Spectrum>();auto& fft=*fftStorage;auto frameStorage=std::make_unique<SpectrumFrame>();auto& frame=*frameStorage;frame.rate=sr;auto profileStorage=std::make_unique<PeakProfile>();auto& profile=*profileStorage;int pos=0;
  const int n=int(sr*8.05);for(int i=0;i<n;++i){double t=i/sr;bool on=!transient||std::fmod(t,.4)<.080;double env=on?1:0;
    double a=.5*std::sin(2*pi*65*t),b=second*std::sin(2*pi*1500*t),side=connected?env*(a+b+.035*std::sin(2*pi*6500*t)):0;
    double main=overlap?(.24*std::sin(2*pi*65*t)+.24*std::sin(2*pi*1500*t)+.18*std::sin(2*pi*6500*t)):.3*std::sin(2*pi*300*t);
    if(i%64==0)learner.beginBlock(sr,s.cross,connected);AnalysisSample sample;e.tick(main,main,side,-side,connected,&sample);learner.push(sample);
    frame.l[pos]=frame.r[pos]=float(main);frame.sl[pos]=float(side);frame.sr[pos]=float(-side);if(++pos==FFTSize){pos=0;profile.add(fft.analyze(frame),fft.analyze(frame,true),sr);}
  }auto dStorage=std::make_unique<LearnData>();auto& d=*dStorage;check(learner.take(d),"capture complete");return {d,profile};
}
int main(){try{for(double sr:{44100.,48000.,96000.,192000.}){
  auto a=record(sr,true,.32);auto g=recommend(a.data,&a.profile);check(g.status==GuessStatus::Ready&&g.transient,"transient ready");check(g.peakCount==2&&std::abs(g.peakHz[0]-65)<sr/FFTSize+1&&std::abs(g.peakHz[1]-1500)<sr/FFTSize+1,"dominant recurring peaks");check(g.bands[0].selected&&g.bands[2].selected&&!g.bands[1].selected&&!g.bands[3].selected,"only strong peak bands");
  auto b=record(sr,true,.10);auto h=recommend(b.data,&b.profile);check(h.peakCount==1&&h.bands[0].selected&&h.bands[2].selected&&h.bands[2].source==ExternalBand,"weak secondary excluded from dominant rank but local conflict compressed");
  std::cout<<"PASS "<<sr<<" Hz transient primary/secondary ranking and independent weaker-band decision\n";
}auto a=record(48000,false,.32);auto g=recommend(a.data,&a.profile);check(g.status==GuessStatus::Ready&&!g.transient,"sustained overlap");auto b=record(48000,true,.32,false);check(recommend(b.data,&b.profile).status!=GuessStatus::Ready,"no relevant overlap");auto c=record(48000,true,.32,true,false);check(recommend(c.data,&c.profile).status==GuessStatus::NoSignal,"no aux signal");
  std::array<double,3> x{1,2,3},y=x;check(unchanged(x,y),"unchanged guard");y[1]=2.1;check(!unchanged(x,y),"manual edit guard");std::cout<<"PASS sustained/no overlap/no signal/manual edit guard\n";
  auto lStorage=std::make_unique<Learner>();auto& l=*lStorage;auto t=l.start();l.cancel();auto t2=l.start();check(t!=t2,"token uniqueness");check(l.beginBlock(48000,{120,800,4000},true),"begin");AnalysisSample s;for(int i=0;i<960*LearnWindows;++i)l.push(s);auto dStorage=std::make_unique<LearnData>();auto& d=*dStorage;check(l.take(d)&&d.token==t2,"one shot token");check(!l.take(d),"no duplicate result");std::cout<<"PASS one-shot capture\n";
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
