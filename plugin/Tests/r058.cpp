#include "../DSP/OutputReview.h"
#include <iostream>
#include <stdexcept>
using namespace mb4;
void check(bool v,const char* s){if(!v)throw std::runtime_error(s);}
ReviewCapture capture(double rate){ReviewCapture c;auto f=std::make_unique<SpectrumFrame>();f->rate=rate;f->routeGeneration=1;f->resetGeneration=1;for(int k=0;k<int(std::ceil(rate*2/FFTSize));++k){f->sequence=k+1;for(int n=0;n<FFTSize;++n){double t=(k*FFTSize+n)/rate;double x=(std::fmod(t,.5)<.25?.3:.025)*std::sin(2*pi*440*t);f->l[n]=x;f->r[n]=-x;f->sl[n]=f->sr[n]=.3*std::sin(2*pi*440*t);}c.append(*f);}return c;}
int main(){try{
  for(double rate:{44100.,48000.,96000.,192000.}){auto c=capture(rate);check(c.usable()&&c.samples.size()==size_t(rate*2),"bounded contiguous capture");Settings base;base.count=1;base.band[0].source=InternalFull;Settings bad=base,good=base;bad.band[0].threshold=-60;bad.band[0].ratio=20;bad.band[0].range=60;good.band[0].threshold=-15;good.band[0].ratio=2;good.band[0].range=3;
    OutputReview r(c,base,bad,good,false,Strength::Moderate);while(!r.advance(512,100.)){}check(r.usable()&&r.softened()&&r.acceptable(),"excessive attenuation candidate replaced");check(r.original().rmsDb()-r.reference().rmsDb()<-15,"bad candidate strongly attenuated");check(r.chosen().rmsDb()-r.reference().rmsDb()>-5,"corrected candidate preserves level");std::cout<<rate<<" original "<<r.original().rmsDb()-r.reference().rmsDb()<<" chosen "<<r.chosen().rmsDb()-r.reference().rmsDb()<<" dB\n";
    OutputReview mild(c,base,good,bad,false,Strength::Moderate);while(!mild.advance()){}check(mild.acceptable()&&!mild.softened(),"acceptable original retained");
    auto ext=bad;ext.band[0].source=ExternalFull;auto extGood=good;extGood.band[0].source=ExternalFull;OutputReview side(c,base,ext,extGood,true,Strength::Moderate);while(!side.advance()){}check(side.softened()&&side.acceptable(),"external extreme reduction guarded");
  }
  {auto c=capture(48000);Settings ref;ref.count=1;ref.band[0].source=InternalFull;Guess g,e;auto& q=g.bands[0];q.selected=true;q.ratio=8;q.range=12;q.threshold=-40;auto original=q;softenRecommendation(g,e,1);auto make=[&](const GuessBand& q){auto s=ref;s.band[0].ratio=q.ratio;s.band[0].range=q.range;s.band[0].threshold=q.threshold;return s;};OutputReview r(c,ref,make(original),make(q),false,Strength::Moderate);while(!r.advance()){}check(r.softened()&&!r.acceptable(),"real one-step softening improves but unsafe result still needs manual approval");std::cout<<"Actual softening "<<r.original().rmsDb()-r.reference().rmsDb()<<" -> "<<r.chosen().rmsDb()-r.reference().rmsDb()<<" dB (caution remains)\n";}
  {auto c=capture(48000.);Settings ref;ref.count=1;ref.output=13.5;Settings limited=ref;limited.peakProtection=2;
    OutputReview standard(c,ref,limited,limited,false,Strength::Moderate),limiter(c,ref,limited,limited,false,Strength::Moderate,CompressionFlavor::Limiting);
    while(!standard.advance()){}while(!limiter.advance()){}
    check(limiter.chosen().guardReduction>1.&&limiter.chosen().guardReduction<6.,"intentional moderate limiter guard activity");
    check(!standard.acceptable()&&limiter.acceptable(),"only limiter style permits intentional bounded guard activity");
    ref.output=24.;limited=ref;limited.peakProtection=2;
    OutputReview extreme(c,ref,limited,limited,false,Strength::Moderate,CompressionFlavor::Limiting);while(!extreme.advance()){}
    check(extreme.chosen().guardReduction>6.&&!extreme.acceptable(),"limiter still guards excessive limiting");
    OutputReview external(c,ref,limited,limited,true,Strength::Moderate,CompressionFlavor::Limiting);while(!external.advance()){}check(!external.acceptable(),"external guard stays conservative");
    std::cout<<"PASS R072 limiter-aware output review: "<<limiter.chosen().guardReduction<<" dB intentional guard\n";}
  ReviewCapture c;auto f=std::make_unique<SpectrumFrame>();f->rate=48000;f->sequence=1;c.append(*f);f->sequence=3;c.append(*f);check(c.samples.size()==FFTSize&&!c.usable(),"dropped frame not concatenated");Settings s;OutputReview absent(std::move(c),s,s,s,false,Strength::Light);check(absent.complete()&&!absent.usable(),"missing capture not certified");
  Guess g,e;g.bands[0].selected=true;g.bands[0].ratio=5;g.bands[0].range=20;g.bands[0].focus.depth=30;g.bands[0].focus.hz=440;softenRecommendation(g,e,1);check(g.bands[0].ratio==3.6&&g.bands[0].focus.hz==440&&g.bands[0].focus.depth==19.5,"soften only strength not frequency");
  std::cout<<"PASS R058 bounded output review\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
