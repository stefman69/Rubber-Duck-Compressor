#include "../DSP/OutputReview.h"
#include <iostream>
#include <stdexcept>
using namespace mb4;
static void check(bool v,const char* m){if(!v)throw std::runtime_error(m);}
static Settings settings(){Settings s;s.count=1;s.dynamicsResponse=OpticalResponse;auto& b=s.band[0];b.source=InternalFull;b.spectral=false;b.threshold=-30.;b.ratio=4.;b.range=24.;b.knee=0.;b.attack=10.;b.release=400.;return s;}
static std::array<double,3> recovery(double rate,double duration){auto e=std::make_unique<Engine>();e->reset(rate);e->set(settings());for(int i=0;i<int(rate*duration);++i)e->tick(.5,-.25,0,0,false);double initial=e->reduction(0),previous=initial;check(initial<-17.9,"equal initial attenuation");std::array<double,3> result{};for(int i=1;i<=int(rate*2.);++i){auto y=e->tick(0,0,0,0,false);double r=e->reduction(0);check(std::isfinite(y[0])&&r>=previous-1e-9&&r<=1e-9,"monotonic dark recovery");previous=r;if(i==int(rate*.06))result[0]=r/initial;if(i==int(rate*.5))result[1]=r/initial;if(i==int(rate*2.))result[2]=r/initial;}return result;}
static double engagement(double rate,double demand){OpticalEnvelope cell;cell.prepare(10,400,rate);double r=0.;for(int i=0;i<int(rate*.008);++i)r=cell.step(-demand,r);return -r/demand;}
static Guess fixture(double run,double spacing,double occupancy,double spread){Guess g;g.status=GuessStatus::Ready;auto& q=g.bands[0];q.selected=q.wide=true;q.source=InternalBand;q.peak=-10.;q.threshold=-22.;q.ratio=3.;q.range=12.;q.attack=18.;q.release=160.;q.character.kind=SignalKind::MidrangePhrases;q.character.crest=6.;q.character.spread=spread;q.character.medianRunMs=run;q.character.intervalMs=spacing;q.character.strongDuty=occupancy;return g;}
int main(){try{
 for(double rate:{44100.,48000.,96000.,192000.}){
  auto e=std::make_unique<Engine>();e->reset(rate);auto s=settings();e->set(s);
  for(double level:{-45.,-30.,-25.,-15.,0.}){const double x=amp(level);for(int i=0;i<int(rate*.25);++i){auto y=e->tick(x,-x*.5,0,0,false);check(std::isfinite(y[0])&&std::abs(y[0]+2*y[1])<1e-12,"stereo gain link");}check(std::abs(e->reduction(0)-curve(level,-30.,4.,0.,24.))<.002,"static transfer law");}
  const auto shortHit=recovery(rate,.1),held=recovery(rate,2.);check(shortHit[0]<.52&&held[0]>.55&&held[2]>shortHit[2]+.07,"illumination duration determines slow recovery");
  const double weak=engagement(rate,3.),strong=engagement(rate,18.);check(strong>weak+.06,"illumination affects normalized attack response");
  // Response changes at a block boundary (even before tick) clear stale cells.
  s.dynamicsResponse=StandardResponse;e->set(s);s.dynamicsResponse=OpticalResponse;e->set(s);double before=e->reduction(0);e->tick(0,0,0,0,false);check(std::abs(e->reduction(0)-before)<.05,"model transition initializes from applied gain");
  OpticalEnvelope cell;cell.prepare(10,400,rate);double r=0.;for(int i=0;i<int(rate*2);++i)r=cell.step(-18.,r);cell.clear();double fresh=cell.step(-3.,-3.);check(std::abs(fresh+3.)<1e-12&&cell.memory<.001,"detector reset clears trapped charge");
  std::cout<<rate<<" Hz: short/held GR remaining at 60ms "<<shortHit[0]<<" / "<<held[0]<<", 500ms "<<shortHit[1]<<" / "<<held[1]<<", 2s "<<shortHit[2]<<" / "<<held[2]<<"; weak/bright attack at 8ms "<<weak<<" / "<<strong<<'\n';
 }
 auto a=fixture(40.,180.,.12,9.),b=fixture(600.,1000.,.80,9.),c=fixture(40.,180.,.12,1.);applyCompressionFlavor(a,Strength::Moderate,CompressionFlavor::Optical,false);applyCompressionFlavor(b,Strength::Moderate,CompressionFlavor::Optical,false);applyCompressionFlavor(c,Strength::Moderate,CompressionFlavor::Optical,false);
 check(b.bands[0].release>a.bands[0].release+60.,"same-intensity optical release follows event history");
 auto target=[](const GuessBand& q){return -curve(q.peak-std::clamp(q.character.crest,3.,18.),q.threshold,q.ratio,q.knee,q.range);};check(target(a.bands[0])>target(c.bands[0])+.25,"even material requires less leveling");
 std::cout<<"Learned optical release: short="<<a.bands[0].release<<" ms, sustained="<<b.bands[0].release<<" ms; dynamic/even GR="<<target(a.bands[0])<<" / "<<target(c.bands[0])<<" dB\nPASS R077 nonlinear photocell response and adaptive optical calibration\n";
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
