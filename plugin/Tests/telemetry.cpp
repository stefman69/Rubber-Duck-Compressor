#include <memory>
#include "../DSP/Telemetry.h"
#include "../DSP/Channels.h"
#include <iostream>
#include <stdexcept>
#include <thread>
using namespace mb4;
void check(bool ok,const char* s){if(!ok)throw std::runtime_error(s);}
void near(double a,double b,double tol,const char* s){if(!std::isfinite(a)||std::abs(a-b)>tol){std::cerr<<a<<" vs "<<b<<"\n";throw std::runtime_error(s);}}
int main(){try{
  for(double rate:{44100.,48000.,96000.,192000.}){
    Settings p;p.band[0].source=ExternalFull;p.band[0].threshold=-20;p.band[0].ratio=4;p.band[0].knee=0;p.band[0].attack=1;p.band[0].mix=.5;p.masterMix=.5;Engine e;e.reset(rate);e.set(p);
    for(int i=0;i<int(rate*.1);++i)e.tick(.2,.3,1,1,true);
    near(e.effectiveReduction(0),db(.75+.25*amp(-15)),1e-8,"effective GR");
    p.band[0].bypass=true;e.set(p);for(int i=0;i<int(rate*.3);++i)e.tick(.2,.3,1,1,true);near(e.effectiveReduction(0),0,1e-8,"bypass meter");
    p.audition=0;p.output=-6;e.set(p);for(int i=0;i<int(rate*.4);++i){auto y=e.tick(.2,.3,.4,-.6,true);if(i==int(rate*.4)-1){near(y[0],.4*amp(-6),1e-8,"external listen L");near(y[1],-.6*amp(-6),1e-8,"external listen R");}}
    // R045 intentionally crossfades source changes for 15 ms, including audition.
    // Verify every sample of the transition, both channels, and settled source.
    const int fade=std::max(1,int(rate*.015));
    p.band[0].source=InternalFull;e.set(p);
    for(int i=0;i<=fade;++i){auto y=e.tick(.2,.3,.4,-.6,true);double t=double(i)/fade;
      near(y[0],(.4+t*(.2-.4))*amp(-6),1e-8,"internal listen L source fade");
      near(y[1],(-.6+t*(.3+.6))*amp(-6),1e-8,"internal listen R source fade");}
    p.band[0].source=ExternalFull;e.set(p);
    for(int i=0;i<=fade;++i){auto y=e.tick(.2,.3,.4,-.6,false);double t=double(i)/fade;
      near(y[0],.2*(1.-t)*amp(-6),1e-8,"disconnected audition L source fade");
      near(y[1],.3*(1.-t)*amp(-6),1e-8,"disconnected audition R source fade");}
    p.audition=-1;Engine ref;ref.reset(rate);ref.set(p);e.set(p);for(int i=0;i<int(rate*.5);++i){double x=.2*std::sin(2*pi*440*i/rate);auto a=e.tick(x,x,0,0,false),b=ref.tick(x,x,0,0,false);if(i>rate*.4)near(a[0],b[0],1e-8,"audition exit");}
    auto fStorage=std::make_unique<SpectrumFrame>();auto& f=*fStorage;f.rate=rate;for(int i=0;i<FFTSize;++i){f.l[i]=float(.5*std::sin(2*pi*64*i/FFTSize));f.r[i]=-f.l[i];}auto fftStorage=std::make_unique<Spectrum>();auto& fft=*fftStorage;auto sp=fft.analyze(f);int peak=int(std::max_element(sp.begin(),sp.end())-sp.begin());check(peak==64,"FFT peak frequency");near(sp[64],db(.5),.001,"FFT amplitude anti-phase");
  }
  std::cout<<"PASS effective GR, detector audition/exit and stereo FFT amplitude at four rates\n";
  // Filtered audition equals a soloed, dry corresponding detector band.
  for(int b=0;b<4;++b){Settings p;p.audition=b;p.band[b].source=ExternalBand;Engine e,ref;e.reset(48000);ref.reset(48000);e.set(p);Settings q;q.band[b].solo=true;ref.set(q);for(int i=0;i<4800;++i){double x=.5*std::sin(2*pi*300*i/48000.);auto a=e.tick(0,0,x,-x,true),z=ref.tick(x,-x,0,0,false);near(a[0],z[0],1e-12,"filtered listen");near(a[1],z[1],1e-12,"filtered listen R");}}
  std::cout<<"PASS filtered detector listen for all four bands\n";
  double a=.3,b=.4,c=.5,d=-.6;double* in[]{&a,&b,&c,&d};
  for(bool stereo:{false,true})for(int sc:{0,1,2}){Channels ch{true,stereo,sc>0,sc==2,true,stereo};auto x=ch.read(in,0);near(x[0],a,0,"main L");near(x[1],stereo?b:a,0,"main R");near(x[2],sc?c:0,0,"SC L");near(x[3],sc==2?d:sc?c:0,0,"SC R");check(ch.sideConnected()==(sc!=0),"SC connected");auto y=ch.adapt({.4,.2});near(y[0],stereo?.4:.3,1e-12,"output fold");}
  std::cout<<"PASS six mono/stereo bus arrangements, no-sidechain and mono/stereo sidechain\n";
  auto tStorage=std::make_unique<Telemetry>();auto& t=*tStorage;t.reset(48000);for(int i=0;i<FFTSize;++i)t.push(.25,-.5,.125,.25,{-3,-6,-9,-12});MeterValues m{};t.meters(m);for(int j=0;j<8;++j)near(m[j],std::array<float,8>{.25,.5,.125,.25,3,6,9,12}[j],1e-6,"meter level");auto frameStorage=std::make_unique<SpectrumFrame>();auto& frame=*frameStorage;check(t.popLatest(frame),"frame delivered");near(frame.r[FFTSize-1],-.5,0,"frame content");check(!t.popLatest(frame),"queue empty");
  for(int i=0;i<FFTSize*8;++i)t.push(1,1,1,1,{});check(t.popLatest(frame),"full queue survives");check(!t.popLatest(frame),"full queue drained");for(int i=0;i<FFTSize;++i)t.push(.125,.125,0,0,{});check(t.popLatest(frame),"queue resumes");near(frame.l[0],.125,0,"queue resumed content");
  // The producer can finish between an empty pop and the completion check.
  // Drain after joining, even if no frame was observed while it was running.
  // Exercise both a deliberately delayed consumer and normal concurrent reads.
  for(bool delayedConsumer:{true,false}){
    t.reset(48000);const unsigned epoch=t.resetVersion();
    check(!t.popLatest(frame),"SPSC starts empty");
    std::atomic<bool> done{false};
    std::thread producer([&]{
      for(int k=1;k<=100;++k){
        for(int j=0;j<FFTSize;++j)t.push(k,-k,k*.5,-k*.5,{},k*.25,-k*.25,3);
        if(k%3==0)std::this_thread::yield();
      }
      done.store(true,std::memory_order_release);
    });
    int received=0;bool intact=true;unsigned last=0;
    auto consume=[&]{
      if(!t.popLatest(frame))return false;
      ++received;
      const float k=frame.l[0];
      if(frame.sequence<=last||frame.resetGeneration!=epoch||frame.rate!=48000||k<1||k>100||k!=std::floor(k))intact=false;
      last=frame.sequence;
      for(int j=0;j<FFTSize;++j)
        if(frame.l[j]!=k||frame.r[j]!=-k||frame.ol[j]!=k*.5f||frame.orr[j]!=-k*.5f||frame.sl[j]!=k*.25f||frame.sr[j]!=-k*.25f)intact=false;
      return true;
    };
    if(!delayedConsumer){
      while(!done.load(std::memory_order_acquire))if(!consume())std::this_thread::yield();
    }
    producer.join();
    while(consume()){} // The producer is stopped, so this drain is bounded.
    check(received>0,"SPSC delivered at least one frame after final drain");
    check(intact,"SPSC intact: all channels, frame epoch and sequence");
    check(!t.popLatest(frame),"SPSC final queue empty");
    std::cout<<"PASS SPSC "<<(delayedConsumer?"delayed consumer":"concurrent consumer")<<": "<<received<<" intact latest frames\n";
  }
  std::cout<<"PASS meter values, FFT frame queue saturation/recovery, concurrent transfer\n";
  // Closed editor: retain activity meters without producing display frames.
  t.reset(48000);
  for(int i=0;i<FFTSize;++i)t.push(.25,-.5,.125,.25,{-3,-6,-9,-12},.75,-.5,3,{.1,.2,.3,.4},{-1,-2,-3,-4},{.2,.3,.4,.5},nullptr,false,false);
  t.meters(m);near(m[0],.25,0,"hidden main activity");near(m[8],.75,0,"hidden aux activity");near(m[4],0,0,"hidden visual gain meter");near(m[10],0,0,"hidden visual detector meter");check(!t.popLatest(frame),"closed editor no visual frames");
  for(int i=0;i<FFTSize;++i)t.push(.125,-.25,.125,.25,{-3,-6,-9,-12},.5,-.25,3,{.1,.2,.3,.4});
  check(t.popLatest(frame),"reopened editor frame resumes");near(frame.l[0],.125,0,"no stale partial visual frame");t.meters(m);near(m[4],3,0,"reopened editor visual meters resume");
  std::cout<<"PASS R096 hidden meter/visual demand and capture restart\n";
  // Independent raw main / auxiliary spectra, source-specific detector and output gain.
  for(double rate:{44100.,48000.,96000.,192000.}){
    auto teleStorage=std::make_unique<Telemetry>();auto& tele=*teleStorage;tele.reset(rate);auto fftStorage=std::make_unique<Spectrum>();auto& fft=*fftStorage;auto frameStorage=std::make_unique<SpectrumFrame>();auto& frame=*frameStorage;MeterValues m{};
    for(int i=0;i<FFTSize;++i){double main=.2*std::sin(2*pi*32*i/FFTSize),side=.8*std::sin(2*pi*128*i/FFTSize);tele.push(main,-main,main,-main,{},side,-side,3,{.1,.2,.3,.4});}
    check(tele.sideChannels()==3,"stereo aux active");check(tele.popLatest(frame),"paired FFT frame");auto a=fft.analyze(frame),b=fft.analyze(frame,true);
    check(std::max_element(a.begin(),a.end())-a.begin()==32,"main frequency independent");check(std::max_element(b.begin(),b.end())-b.begin()==128,"side frequency independent");near(a[32],db(.2),.001,"main FFT level");near(b[128],db(.8),.001,"side FFT level");check(a[128]<-90&&b[32]<-90,"no spectrum crosstalk");
    tele.meters(m);check(m[8]>.79&&m[9]>.79,"aux meter level");for(int j=0;j<4;++j)near(m[10+j],.1*(j+1),1e-6,"detector telemetry");
    for(int i=0;i<FFTSize;++i)tele.push(0,0,0,0,{},.7,.7,0,{});check(tele.sideChannels()==0,"aux inactive");tele.meters(m);near(m[8],0,0,"aux meter disconnected");check(tele.popLatest(frame),"silent aux frame");near(fft.analyze(frame,true)[128],-160,1e-5,"disconnected aux zero");
    Settings p;for(auto& band:p.band){band.source=ExternalFull;band.threshold=-30;band.ratio=10;band.knee=0;band.attack=.1;band.release=5;band.range=60;}
    Engine e,ref;e.reset(rate);ref.reset(rate);e.set(p);Settings q;ref.set(q);double wet=0,dry=0;
    for(int i=0;i<int(rate*.1);++i){double x=.1*std::sin(2*pi*440*i/rate);auto y=e.tick(x,x,.5,.5,true),z=ref.tick(x,x,0,0,false);if(i>rate*.08){wet+=y[0]*y[0];dry+=z[0]*z[0];}}
    near(e.detectorAmplitude(0),.5,1e-12,"actual detector input");near(e.effectiveReduction(0),.9*(-30-db(.5)),1e-6,"external reduction");near(10*std::log10(wet/dry),e.effectiveReduction(0),1e-5,"audible external ducking");
    p.band[0].ratio=1;e.set(p);for(int i=0;i<int(rate*.1);++i)e.tick(.1,.1,.5,.5,true);near(e.effectiveReduction(0),0,1e-6,"ratio one never compresses");
    for(int i=0;i<int(rate*.1);++i)e.tick(.1,.1,0,0,false);near(e.detectorAmplitude(1),0,0,"detector disconnect");near(e.effectiveReduction(1),0,1e-6,"release after disconnect");
  }
  std::cout<<"PASS R004 sidechain FFT separation, aux peak/status, detector levels, audible ducking, unity ratio, disconnect at four rates\n";
  check(spectrumPosition(-120)==0&&spectrumPosition(-90)==.1&&spectrumPosition(12)==1&&spectrumPosition(-30)>spectrumPosition(-60),"deep thresholds and readable spectrum mapping");for(double f:{20.,40.,120.,800.,4000.,16000.,20000.})near(graphFrequency(graphPosition(f)),f,1e-8,"log mapping");std::cout<<"PASS crossover graph log mapping\nPASS ALL TELEMETRY TESTS\n";
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}}
