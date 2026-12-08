#include "../DSP/OutputReview.h"
#include <iostream>
#include <stdexcept>
using namespace mb4;
static void check(bool v,const char* m){if(!v)throw std::runtime_error(m);}
static Guess fixture(bool hit,bool external=false){Guess g;g.status=GuessStatus::Ready;g.transient=hit;auto& q=g.bands[0];q.selected=true;q.source=external?ExternalBand:InternalBand;q.wide=true;q.peak=-10.;q.threshold=-14.;q.ratio=3.;q.knee=2.;q.range=8.;q.attack=hit?8.:26.;q.release=hit?65.:240.;q.character.kind=hit?SignalKind::ShortHits:SignalKind::SustainedLow;q.character.crest=hit?16.:4.;q.character.spread=hit?13.:2.;q.character.intervalMs=hit?200.:850.;q.character.medianRunMs=hit?40.:400.;return g;}
int main(){try{
  check(strengthCount==5&&int(Strength::HeavyPlus)==4,"stable preference IDs");
  check(compressionStyleMenuOrder[9]==int(CompressionFlavor::Limiting)&&compressionStyleMenuOrder[10]==int(CompressionFlavor::TrueLimiting),"limiters last; saved IDs unchanged");
  for(auto f:{CompressionFlavor::FET,CompressionFlavor::Parallel,CompressionFlavor::VCA,CompressionFlavor::Optical,CompressionFlavor::VariableMu,CompressionFlavor::Tape,CompressionFlavor::Limiting,CompressionFlavor::TrueLimiting}){
    double last=-1.;for(int m=0;m<strengthCount;++m){auto a=fixture(true),b=fixture(false);applyCompressionFlavor(a,Strength(m),f,false);applyCompressionFlavor(b,Strength(m),f,false);const auto& x=a.bands[0];const auto& y=b.bands[0];check(x.release!=y.release,"same style and intensity retain audio-dependent release");if(!limitingStyle(f))check(x.attack!=y.attack||x.ratio!=y.ratio,"same intensity retains audio-dependent attack or ratio");const double ref=y.peak-(styleRms(f)?std::clamp(y.character.crest,3.,18.):0.);const double gr=f==CompressionFlavor::VariableMu?-muCurve(ref,y.threshold,y.ratio,y.knee,y.range):-curve(ref,y.threshold,y.ratio,y.knee,y.range);check(std::isfinite(gr)&&gr>=last-1e-5,"ordered five-level measured reduction");last=gr;
      auto ext=fixture(true,true);const auto old=ext.bands[0];applyCompressionFlavor(ext,Strength(m),f,true,&b);const auto& z=ext.bands[0];check(z.range==old.range&&z.threshold==old.threshold&&z.ratio==old.ratio&&z.mix==old.mix&&z.source==old.source,"external calibrated depth and routing preserved");
    }
  }
  // The new responses are used by the conventional engine, not just menu text.
  for(double rate:{44100.,48000.,96000.}){std::array<double,4> recovery{};int k=0;for(int mode:{StandardResponse,FetResponse,VcaResponse,TapeResponse}){auto e=std::make_unique<Engine>();e->reset(rate);Settings s;s.count=1;s.dynamicsResponse=mode;auto& b=s.band[0];b.source=InternalFull;b.spectral=false;b.threshold=-25.;b.ratio=4.;b.range=12.;b.attack=2.;b.release=120.;e->set(s);for(int i=0;i<int(rate*.3);++i)e->tick(.6,-.6,0.,0.,false);for(int i=0;i<int(rate*.045);++i){auto x=e->tick(0.,0.,0.,0.,false);check(std::isfinite(x[0]),"finite model envelope");}recovery[k++]=e->reduction(0);}check(std::abs(recovery[1]-recovery[2])>.01&&std::abs(recovery[2]-recovery[3])>.01,"distinct FET, VCA and tape recovery");}
  std::cout<<"PASS R074 audio-driven styles, five strengths, external isolation and response separation\n";
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
