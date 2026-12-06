#include "../DSP/Learn.h"
#include <thread>
#include <memory>
#include <stdexcept>
#include <iostream>
using namespace mb4;
void check(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
int main(){try{
  auto l=std::make_unique<Learner>();auto data=std::make_unique<LearnData>();
  const std::array<double,3> cross{120,800,4000};
  AnalysisSample a;a.mainPeak=.5;a.mainPower[0]=.25;a.sidePeak[0]=.5;
  for(double rate:{44100.,48000.,96000.,192000.}){
    auto old=l->start(true);check(l->beginBlock(rate,cross,true,old),"initial capture");
    for(int i=0;i<int(rate);++i)l->push(a);check(l->percent()>0,"capture progressing");
    l->cancel();check(!l->capturing()&&l->percent()==0,"midblock cancel");
    for(int i=0;i<int(rate*8);++i)l->push(a);check(!l->take(*data),"canceled block cannot publish");
    auto next=l->start(true);check(!l->capturing(),"superseded block cannot keep capturing");
    check(l->beginBlock(rate,cross,true,next),"replacement starts");
    for(int i=0;i<int(rate);++i)l->push(a);l->resetAudio();check(!l->capturing(),"reset invalidates active audio context");
    check(l->beginBlock(rate,cross,true,next)&&l->percent()==0,"reset restarts capture");
    for(int i=0;i<int(rate*8);++i)l->push(a);check(l->take(*data)&&data->token==next&&!l->capturing(),"fresh result only");
    l->cancel();
    auto t=std::make_unique<Telemetry>();t->reset(rate);t->observeRoute(3);auto r=t->routeVersion();t->reset(rate);t->observeRoute(3);check(t->routeVersion()==r&&t->sideChannels()==3,"stable route republished after reset");
    t->observeTransport(false);t->observeRoute(3);t->observeTransport(true);t->observeRoute(3);check(t->routeVersion()==r&&t->sideChannels()==3,"stable aux through stop/resume");t->observeRoute(3,1);check(t->routeVersion()==r+1&&t->sideChannels()==3,"main stereo to mono is a route change");
    std::cout<<"PASS cancellation, reset and stable routing at "<<rate<<" Hz\n";
  }
  // Concurrent SPSC spectrum queue: producer changes route and reset epoch,
  // consumer validates slot integrity even when frame drops occur.
  auto t=std::make_unique<Telemetry>();t->reset(48000);
  std::atomic<bool> done{false};std::atomic<unsigned> received{0};
  std::thread producer([&]{for(int j=1;j<=180;++j){if(j%15==0)t->reset(48000);t->observeRoute(j%2?3:0);for(int n=0;n<FFTSize;++n)t->push(j,-j,j*.5,-j*.5,{},j,-j,j%2?3:0);if(j%3==0)std::this_thread::yield();}done.store(true,std::memory_order_release);});
  bool intact=true;unsigned last=0;auto f=std::make_unique<SpectrumFrame>();
  auto consume=[&]{if(f->sequence<=last)intact=false;last=f->sequence;for(int n=0;n<FFTSize;++n)if(f->l[n]!=f->l[0]||f->r[n]!=-f->l[0]||f->ol[n]!=f->l[0]*.5f||f->orr[n]!=-f->l[0]*.5f)intact=false;++received;};
  while(!done.load(std::memory_order_acquire)){if(t->popNext(*f))consume();else std::this_thread::yield();}while(t->popNext(*f))consume();producer.join();check(intact&&received>0,"SPSC slot integrity and sequence");std::cout<<"PASS concurrent telemetry integrity, "<<received<<" complete frames\n";
  // Concurrent request replacement/cancellation with one producer and consumer.
  // The audio thread never writes UI-owned request metadata.
  auto live=std::make_unique<Learner>();std::atomic<bool> stop{false};std::atomic<unsigned> blocks{0},snapshots{0};std::atomic<bool> coherent{true};FocusPlan first{};first[0].hz=50;first[0].q=2.;live->start(cross,first,false);std::thread audio([&]{while(!stop.load(std::memory_order_acquire)){auto r=live->requested();if(r.token){++snapshots;unsigned i=r.token-1;if(!r.overrideCross||r.cross[1]!=800+i%50||r.internal!=bool(i%2)||r.focus[0].hz!=50+i%100||r.focus[0].q!=2.)coherent.store(false);}if(live->beginBlock(8000,r.overrideCross?r.cross:cross,true,r.token))for(int i=0;i<256&&live->capturing();++i)live->push(a);++blocks;}});
  // Do not race the entire UI loop against thread startup: hold one known
  // valid request until the audio worker has actually observed it.
  while(!snapshots.load(std::memory_order_acquire))std::this_thread::yield();
  for(int i=1;i<10000;++i){FocusPlan f{};f[0].hz=50+i%100;f[0].q=2.;auto id=live->start({120.,800.+i%50,4000.},f,i%2);auto req=live->requested();check(req.token==id&&req.overrideCross&&req.cross[1]==800+i%50&&req.internal==bool(i%2),"UI request snapshot");if(i%3==0)live->cancel();live->take(*data);if(i%10==0)std::this_thread::yield();}live->cancel();stop.store(true,std::memory_order_release);audio.join();check(blocks>0&&snapshots>0&&coherent.load(),"audio concurrent progress and coherent request metadata");std::cout<<"PASS 10000 concurrent request replacements, "<<blocks<<" audio blocks\n";
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
