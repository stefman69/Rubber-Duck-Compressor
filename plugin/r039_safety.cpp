#include "SignalFixtures.h"
#include <chrono>
int main(){try{
  auto a=capture(9,48000.,2,1.,true),b=capture(9,48000.,2,.25,true);
  auto x=recommendDetectorAwareInternal(a->d,2,Strength::Moderate,&a->spectrum,cross),y=recommendDetectorAwareInternal(b->d,2,Strength::Moderate,&b->spectrum,cross);
  check(x.bands[0].selected&&x.bands[0].wide&&x.bands[1].selected&&!x.bands[1].wide,"wide low band, selective upper band");
  for(int i=0;i<2;++i){auto p=x.bands[i],q=y.bands[i];check(p.detectorCalibrated&&q.detectorCalibrated&&p.character.kind==q.character.kind&&p.wide==q.wide,"scale-invariant decision");check(std::abs((q.threshold-p.threshold)-db(.25))<.1,"threshold tracks input trim");}
  auto change=capture(10,48000.,2,1.,true);auto prior=recommendProfiledInternal(change->d,2,Strength::Moderate,&change->spectrum,cross),adapt=recommendDetectorAwareInternal(change->d,2,Strength::Moderate,&change->spectrum,cross);check(prior.bands[0].character.kind==SignalKind::Unknown&&same(prior.bands[0],adapt.bands[0])&&!adapt.bands[0].wide&&!adapt.bands[0].detectorCalibrated,"changing role fallback");
  auto silence=capture(5,48000.,1,1.,true);check(recommendDetectorAwareInternal(silence->d,1,Strength::Heavy,&silence->spectrum,cross).status==GuessStatus::NoSignal,"silence rejected");
  auto isolated=capture(7,48000.,1,1.,true);auto i=recommendProfiledInternal(isolated->d,1,Strength::Heavy,&isolated->spectrum,cross).bands[0],j=recommendDetectorAwareInternal(isolated->d,1,Strength::Heavy,&isolated->spectrum,cross).bands[0];check(same(i,j)&&!j.detectorCalibrated&&!j.wide,"isolated event fallback");
  // Check actual two-band processing with independent learned settings and
  // linked stereo. No extras, so the two channels must retain their ratio.
  Settings s;s.count=2;s.cross=cross;for(int k=0;k<2;++k){auto q=x.bands[k];auto& v=s.band[k];v.source=q.source;v.spectral=!q.wide;v.threshold=q.threshold;v.ratio=q.ratio;v.attack=q.attack;v.release=q.release;v.knee=q.knee;v.range=q.range;v.mix=q.mix;}
  auto e=std::make_unique<Engine>();e->reset(48000);e->set(s);double max0=0,max1=0;for(int k=0;k<48000*2;++k){double z=signal(9,k/48000.);auto out=e->tick(z,-.7*z,0.,0.,false);check(std::isfinite(out[0])&&std::abs(out[1]+.7*out[0])<1e-8,"split mixed modes linked and finite");max0=std::max(max0,-e->effectiveReduction(0));max1=std::max(max1,-e->effectiveReduction(1));}check(max0>0.1&&max1>0.05&&max0<=x.bands[0].range+.02&&max1<=x.bands[1].range+.02,"both bands controlled within range");
  std::cout<<"PASS split modes, trim invariance, silence, changing-role and isolated-event fallback; max GR "<<max0<<", "<<max1<<std::endl;
  for(double sr:{48000.,192000.}){auto probe=std::make_unique<InternalDetectorProbe>();probe->reset(sr);double sum=0;auto start=std::chrono::steady_clock::now();for(int k=0;k<int(sr);++k){double l=signal(0,k/sr),r=.5*signal(3,k/sr);sum+=probe->tick(l,r,cross,4)[0];}double seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();std::cout<<"Probe-only wall seconds per audio second at "<<sr<<": "<<seconds<<" checksum "<<sum<<std::endl;}
  return 0;
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
