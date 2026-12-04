#include "../DSP/Learn.h"
#include <iostream>
#include <memory>
#include <stdexcept>
using namespace mb4;
void check(bool v,const char* m){if(!v)throw std::runtime_error(m);}
void lobe(PeakProfile& p,double hz,double spread,double a,double b){for(int k=1;k<p.bins();++k){const double w=std::exp(-.5*std::pow((p.hz(k)-hz)/spread,2));p.main[k]+=a*w*p.frames;p.side[k]+=b*w*p.frames;}}
struct Capture{LearnData data;PeakProfile profile;};
std::unique_ptr<Capture> captureAudio(const std::array<double,3>& cross,const FocusPlan& plan={}){
  constexpr double sr=48000.;auto c=std::make_unique<Capture>();auto l=std::make_unique<Learner>();auto fr=std::make_unique<SpectrumFrame>();auto fft=std::make_unique<LongSpectrum>();fr->rate=sr;fr->routeGeneration=fr->resetGeneration=1;
  const auto tok=l->start(cross,plan);Engine e;e.reset(sr);Settings s;s.count=2;s.cross=cross;
  for(int b=0;b<2;++b)if(plan[b].hz>0){s.band[b].focus=true;s.band[b].source=ExternalBand;s.band[b].focusHz=plan[b].hz;s.band[b].focusQ=plan[b].q;}e.set(s);
  int pos=0;for(int i=0;i<int(sr*8.05);++i){double t=i/sr;const double main=.15*std::sin(2*pi*65*t)+.18*std::sin(2*pi*105*t)+.14*std::sin(2*pi*1500*t);
    const double side=.16*std::sin(2*pi*65*t)+.22*std::sin(2*pi*105*t)+.13*std::sin(2*pi*1500*t);
    if(i%64==0)l->beginBlock(sr,cross,true,tok);AnalysisSample a;e.tick(main,main,side,side,true,&a);l->push(a);fr->l[pos]=fr->r[pos]=float(main);fr->sl[pos]=fr->sr[pos]=float(side);
    if(++pos==FFTSize){pos=0;++fr->sequence;if(fft->append(*fr,false))c->profile.add(fft->main(),fft->side(),sr);}}
  check(l->take(c->data),"actual capture complete");return c;
}
int main(){try{
  const std::array<double,3> original{120,800,4000};Guess guess;guess.status=GuessStatus::Ready;guess.transient=true;
  for(double sr:{44100.,48000.,96000.,192000.}){
    PeakProfile p;p.rate=sr;p.frames=40;p.main.assign(LearnBins,0);p.side.assign(LearnBins,0);
    const double df=sr/LearnFFTSize;
    lobe(p,65,std::max(3.,df*.6),.8,.8);lobe(p,105,std::max(3.,df*.6),1.,1.);lobe(p,1500,20,.6,.6);
    // 2 bands: crossover cannot be below 330 Hz; preserve BOTH bass peaks.
    auto x=proposeCross(p,guess,original,2);auto plan=planFocus(p,guess,x,2);adjustFocusStrength(plan,Strength::Heavy);const auto f=plan[0];
    check(f.combined&&f.width>.65&&f.hz>65&&f.hz<105&&plan[1].hz>1400,"two close bass peaks covered; distant region independent");
    check(shapedFocusResponse(65,f.hz,f.q,f.width,-f.depth,sr)<-.75*f.depth,"low target inside deep valley");
    check(shapedFocusResponse(105,f.hz,f.q,f.width,-f.depth,sr)<-.75*f.depth,"upper target inside deep valley");
    // Capture the actual detector with alternating independent triggers.
    auto capture=std::make_unique<LearnData>();Engine detector;detector.reset(sr);Settings s;s.count=2;s.cross=x;s.band[0].focus=true;s.band[0].source=ExternalBand;s.band[0].focusHz=f.hz;s.band[0].focusQ=f.q;detector.set(s);
    for(int n=0;n<LearnWindows;++n){auto& w=capture->windows[n];const double hz=n<LearnWindows/2?65:105;for(int i=0;i<int(sr*.02);++i){double t=(n*int(sr*.02)+i)/sr;AnalysisSample a;detector.tick(.25,.25,.35*std::sin(2*pi*hz*t),.35*std::sin(2*pi*hz*t),true,&a);w.focusPeak[0]=std::max(w.focusPeak[0],a.focusPeak[0]);w.mainPeak=.25;}}
    Guess g;g.bands[0].selected=true;g.bands[0].threshold=-18;g.bands[0].ratio=12;calibrateFocus(g,*capture,plan,2);check(g.bands[0].focus.combined,"calibration retains combined target");
    // Each frequency must produce its own real attenuation, not merely a preview.
    for(double hz:{65.,105.}){Engine e;e.reset(sr);auto& a=s.band[0];a.focusWidth=f.width;a.focusDepth=f.depth;a.threshold=g.bands[0].threshold;a.ratio=12;a.focusThreshold=a.threshold;a.focusRatio=a.ratio;a.knee=0;a.attack=1;a.release=100;a.range=0;e.set(s);double input=0,output=0;for(int i=0;i<int(sr*1.2);++i){double y=.2*std::sin(2*pi*hz*i/sr),sc=.35*std::sin(2*pi*hz*i/sr);auto z=e.tick(y,y,sc,sc,true);if(i>sr*.6){input+=y*y;output+=z[0]*z[0];}}const double cut=db(std::sqrt(output/input));check(cut<-20,"both isolated triggers produce substantial actual attenuation");std::cout<<"PASS "<<sr<<" Hz rate: target "<<hz<<" Hz, center "<<f.hz<<", width "<<f.width<<", Q "<<f.q<<", actual "<<cut<<" dB\n";}
    // With four bands, the low crossover can keep these independent.
    x=proposeCross(p,guess,original,4);plan=planFocus(p,guess,x,4);check(std::abs(plan[0].hz-65)<15&&std::abs(plan[1].hz-105)<15&&!plan[0].combined&&!plan[1].combined,"independent focus when crossover can separate");
    // Do not widen an unrelated distant peak or fabricate a second target.
    p.main.assign(LearnBins,0);p.side.assign(LearnBins,0);lobe(p,65,std::max(3.,df*.6),1,1);lobe(p,241,std::max(3.,df*.6),.8,.8);plan=planFocus(p,guess,original,1);check(!plan[0].combined,"distant peaks not bridged");
    p.main.assign(LearnBins,0);p.side.assign(LearnBins,0);lobe(p,65,std::max(3.,df*.6),1,1);lobe(p,105,std::max(3.,df*.6),.005,.005);plan=planFocus(p,guess,original,1);check(!plan[0].combined,"weak secondary not bridged");
  }
  {auto first=captureAudio(original);auto g=recommend(first->data,&first->profile,original,2);check(g.status==GuessStatus::Ready,"actual first guess");auto x=proposeCross(first->profile,g,original,2);auto plan=planFocus(first->profile,g,x,2);adjustFocusStrength(plan,Strength::Heavy);check(plan[0].combined&&plan[1].hz>1400,"actual FFT captures combined bass plus separate mid");auto second=captureAudio(x,plan);g=recommend(second->data,&first->profile,x,2);adjustStrength(g,Strength::Heavy);calibrateFocus(g,second->data,plan,2);check(g.bands[0].focus.combined&&g.bands[1].focus.hz>1400,"actual two-pass recommendation retains both");std::cout<<"PASS actual two-pass 65/105 Hz combined / 1500 Hz independent: "<<g.bands[0].focus.hz<<" Hz, width "<<g.bands[0].focus.width<<" oct, threshold "<<g.bands[0].threshold<<" dB\n";}
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
