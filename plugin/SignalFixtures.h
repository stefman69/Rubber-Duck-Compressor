#pragma once
#include "../DSP/Learn.h"
#include <iostream>
#include <memory>
#include <stdexcept>
using namespace mb4;
void check(bool x,const char* m){if(!x)throw std::runtime_error(m);}
constexpr std::array<double,3> cross{120,800,4000};
// Synthesized examples are signal roles, not labelled real instruments.
double signal(int role,double t){const double beat=std::fmod(t,.5);auto sine=[&](double f){return std::sin(2*pi*f*t);};
 switch(role){
 case 0:return .48*std::exp(-beat/.033)*(sine(95)+.35*sine(2100)+.22*sine(6100)); // short hit
 case 1:return (.28+.045*sine(1.4))*sine(72)+.04*sine(144); // sustained bass
 case 2:{double env=.018;for(auto start:{.15,1.22,2.88,4.05,5.83,7.02}){double u=t-start;if(u>=0&&u<.64)env+=.38*std::min({1.,u/.05,(.64-u)/.09});}return env*(sine(330)+.35*sine(660)+.24*sine(1320));} // phrase-like
 case 3:return .13*sine(83)+.11*sine(510)+.09*sine(5500)+.43*std::exp(-beat/.065)*sine(1800); // layered bed
 case 4:return .32*sine(1000); // steady tone
 case 6:return .28*sine(72)+.40*std::exp(-beat/.025)*sine(3100); // two independent bands
 case 8:return (.018+.65*std::exp(-beat/.045))*sine(580); // resonant short hits
 case 9:return .48*std::exp(-beat/.033)*sine(95)+.17*sine(1800); // short low hits with steady upper layer
 case 10:return t<4.?signal(0,t):signal(1,t); // role change during learning
 case 7:return t>2.&&t<2.6?.35*sine(1100):0.; // one isolated event
 default:return 0.;}
}
struct Capture {LearnData d;PeakProfile spectrum;};
std::unique_ptr<Capture> capture(int role,double sr,int count,double gain,bool narrow=false){auto c=std::make_unique<Capture>();auto learner=std::make_unique<Learner>();auto fft=std::make_unique<Spectrum>();SpectrumFrame frame;frame.rate=sr;std::array<LR,3> filters;for(int k=0;k<3;++k)filters[k].set(cross[k],sr);Tree tree;auto probe=std::make_unique<InternalDetectorProbe>();if(narrow)probe->reset(sr);const auto id=learner->start(true);check(learner->beginBlock(sr,cross,true,id),"start");const int frames=std::max(1,int(std::round(sr*.02)))*LearnWindows;int pos=0;
 for(int i=0;i<frames;++i){const double x=gain*signal(role,i/sr);const auto split=tree.tick(x,filters,count);AnalysisSample a;a.mainPeak=a.fullSidePeak=std::abs(x);for(int b=0;b<count;++b){a.mainPower[b]=a.sidePower[b]=split[b]*split[b];a.sidePeak[b]=std::abs(split[b]);}if(narrow){a.narrowMeasured=true;a.narrowPeak=probe->tick(x,-x,cross,count);}learner->push(a);frame.l[pos]=float(x);frame.r[pos]=float(-x);if(++pos==FFTSize){pos=0;auto spec=fft->analyze(frame);c->spectrum.add(spec,spec,sr);}}
 check(learner->take(c->d),"complete");return c;}
bool same(const GuessBand& a,const GuessBand& b){return a.selected==b.selected&&a.threshold==b.threshold&&a.ratio==b.ratio&&a.attack==b.attack&&a.release==b.release&&a.knee==b.knee&&a.range==b.range&&a.mix==b.mix&&a.glue==b.glue&&a.autoMakeup==b.autoMakeup&&a.warmth==b.warmth&&a.source==b.source;}
