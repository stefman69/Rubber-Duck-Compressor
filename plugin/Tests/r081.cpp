#include "SignalFixtures.h"
#include "../DSP/OutputReview.h"
#include <iomanip>
static LearnData distribution(bool dynamic,double gain=1.,bool oneSided=false){
 LearnData d;for(int i=0;i<LearnWindows;++i){auto& w=d.windows[i];const double x=gain*(dynamic?(i%10<2?.48:i%10<5?.12:.045):.20);w.mainPeak=x;w.mainPeakMeasured=w.linkedPowerMeasured=true;w.mainBandPeak[0]=w.peak[0]=x;w.mainLinkedPower[0]=.5*x*x;w.main[0]=w.mainLinkedPower[0]*(oneSided?.5:1.);}
 return d;
}
static Guess named(const LearnData& d,Strength s,CompressionFlavor f,bool calibrate=true){auto g=recommendProfiledInternal(d,1,Strength::Moderate);check(g.status==GuessStatus::Ready,"capture ready");applyCompressionFlavor(g,s,f,false);if(calibrate)calibrateNamedModel(g,d,s,f);return g;}
static Settings settings(const Guess& g,Strength s,CompressionFlavor f){Settings p;p.count=1;p.dynamicsResponse=styleResponse(f);p.saturationCharacter=styleColor(f,OriginalColor);auto& b=p.band[0];const auto& q=g.bands[0];b.source=q.source;b.spectral=!q.wide;b.rms=styleRms(f);b.threshold=q.threshold;b.ratio=q.ratio;b.knee=q.knee;b.range=q.range;b.attack=q.attack;b.release=q.release;b.mix=q.mix;b.detail=styledDetail(q,s,f);b.warmth=q.warmth;b.autoMakeup=q.autoMakeup;b.glue=q.glue;return p;}
int main(){try{
 std::cout<<std::fixed<<std::setprecision(3);
 auto d=distribution(true),steady=distribution(false),quiet=distribution(true,.25),pan=distribution(true,1.,true);
 const auto a=modelDistribution(d,0,true,true),b=modelDistribution(pan,0,true,true),c=modelDistribution(pan,0,true,false);
 check(std::abs(a.loud-b.loud)<1e-10&&std::abs(b.loud-c.loud-10.*std::log10(2.))<1e-10,"linked RMS not stereo average");
 for(int i=1;i<compressionStyleCount;++i){const auto f=compressionFlavor(i);double previous=-1.;for(int k=0;k<strengthCount;++k){auto s=Strength(k);auto g=named(d,s,f),h=named(quiet,s,f);auto& q=g.bands[0];auto& r=h.bands[0];check(std::isfinite(q.threshold)&&q.threshold>=minThreshold&&q.threshold<=0.,"finite calibrated threshold");check(std::abs((q.threshold-r.threshold)-db(4.))<.02,"level-relative threshold");if(f==CompressionFlavor::Upward){const double lift=styledDetail(q,s,f);check(lift>=previous,"upward ordering");previous=lift;continue;}auto dist=modelDistribution(d,0,styleRms(f),true);const double gr=modelReduction(dist.loud,q,f);check(gr>=previous-1e-5,"five-level GR ordering");previous=gr;check(modelReduction(dist.body,q,f)<=gr+.001,"body protected");}
  auto old=named(d,Strength::Moderate,f,false),g=named(d,Strength::Moderate,f),st=named(steady,Strength::Moderate,f);auto& q=g.bands[0];auto& r=st.bands[0];auto dist=modelDistribution(d,0,styleRms(f),true);auto even=modelDistribution(steady,0,styleRms(f),true);
  if(f==CompressionFlavor::Upward){check(q.learnedLiftScale>r.learnedLiftScale&&styledDetail(q,Strength::Moderate,f)>styledDetail(r,Strength::Moderate,f),"upward favors dynamic material");std::cout<<compressionStyleNames[i]<<" Lift dynamic/steady "<<styledDetail(q,Strength::Moderate,f)<<" / "<<styledDetail(r,Strength::Moderate,f)<<'\n';}
  else{std::cout<<compressionStyleNames[i]<<" threshold old/new "<<old.bands[0].threshold<<" / "<<q.threshold<<"; loud/body/steady GR "<<modelReduction(dist.loud,q,f)<<" / "<<modelReduction(dist.body,q,f)<<" / "<<modelReduction(even.loud,r,f)<<'\n';}
 }
 // A previously estimated crest-based reference is especially misleading
 // when the loud peaks and high RMS windows are not the same events.
 auto uneven=d;for(int i=0;i<LearnWindows;++i){auto& w=uneven.windows[i];if(i%10<2){w.main[0]*=.125;w.mainLinkedPower[0]*=.125;}}
 auto raw=named(uneven,Strength::Moderate,CompressionFlavor::Optical,false),fitted=raw;
 const auto measured=modelDistribution(uneven,0,true,true);const auto& orig=raw.bands[0];
 const double intended=modelReduction(orig.peak-std::clamp(orig.character.crest,3.,18.),orig,CompressionFlavor::Optical);
 calibrateNamedModel(fitted,uneven,Strength::Moderate,CompressionFlavor::Optical);
 const double oldGR=modelReduction(measured.loud,orig,CompressionFlavor::Optical),newGR=modelReduction(measured.loud,fitted.bands[0],CompressionFlavor::Optical);
 check(std::abs(newGR-intended)<std::abs(oldGR-intended)-.05,"actual detector domain closer to intended reduction");
 std::cout<<"Mismatched crest optical intended/old/new GR "<<intended<<" / "<<oldGR<<" / "<<newGR<<'\n';
 // Production AnalysisSample path: capture linked power from a left-only signal.
 for(double sr:{44100.,48000.,96000.,192000.}){auto eng=std::make_unique<Engine>();auto l=std::make_unique<Learner>();eng->reset(sr);Settings s;s.count=1;eng->set(s);auto token=l->start(true);check(l->beginBlock(sr,s.cross,true,token),"learner begin");AnalysisSample sample;const int n=int(std::round(sr*.02))*LearnWindows;for(int i=0;i<n;++i){const double x=(i<int(sr*4.)?.10:.40)*std::sin(2*pi*250*i/sr);eng->tick(x,0.,x,0.,true,&sample);l->push(sample);}auto cap=std::make_unique<LearnData>();check(l->take(*cap)&&cap->windows[0].linkedPowerMeasured,"linked power captured");auto link=modelDistribution(*cap,0,true,true),mean=modelDistribution(*cap,0,true,false);check(std::abs(link.loud-mean.loud-10.*std::log10(2.))<1e-8,"actual linked power measurement");auto g=named(*cap,Strength::Moderate,CompressionFlavor::Optical);auto p=settings(g,Strength::Moderate,CompressionFlavor::Optical);eng->reset(sr);eng->set(p);for(int i=0;i<int(sr*.4);++i){auto y=eng->tick(.4*std::sin(2*pi*250*i/sr),0.,0.,0.,false);check(std::isfinite(y[0])&&y[1]==0.,"finite single-sided audio");}std::cout<<sr<<" Hz actual linked vs average RMS "<<link.loud<<" / "<<mean.loud<<" dB\n";}
 // Render the actual revised recommendation and its fallback through the
 // same bounded output review used by the editor, for every named model.
 auto captured=capture(2,48000.,1,1.,true);int accepted=0;
 for(int i=1;i<compressionStyleCount;++i){auto f=compressionFlavor(i);auto g=named(captured->d,Strength::Moderate,f);auto p=settings(g,Strength::Moderate,f);p.peakProtection=limitingStyle(f)?2:0;p.peakAlgorithm=f==CompressionFlavor::TrueLimiting?1:0;
   auto reference=p;reference.peakProtection=0;for(auto& b:reference.band){b.ratio=1.;b.range=b.glue=b.autoMakeup=b.warmth=b.detail=0.;}
   Guess soft=g,extras;softenRecommendation(soft,extras,1,f);auto softened=settings(soft,Strength::Moderate,f);softened.peakProtection=p.peakProtection;softened.peakAlgorithm=p.peakAlgorithm;for(auto& b:softened.band)b.detail*=.65;
   ReviewCapture rc;rc.rate=48000.;for(int n=0;n<96000;++n){const float x=float(signal(2,n/rc.rate));rc.samples.push_back({x,-x,0,0});}
   OutputReview eval(std::move(rc),reference,p,softened,false,Strength::Moderate,f);while(!eval.advance(4096,100.)){}check(eval.usable()&&eval.chosen().finite,"recalibrated model renders finite output");accepted+=eval.acceptable();std::cout<<compressionStyleNames[i]<<" calibrated review RMS "<<eval.chosen().rmsDb()-eval.reference().rmsDb()<<" dB "<<(eval.acceptable()?"accepted":"manual approval")<<'\n';
 }
 check(accepted>=8,"most calibrated named models auto applicable");std::cout<<"Named model review "<<accepted<<"/10 accepted\n";
 // Insufficient evidence or external route must not alter recommendation.
 auto g=named(d,Strength::Moderate,CompressionFlavor::VCA,false);const auto before=g.bands[0];LearnData empty;calibrateNamedModel(g,empty,Strength::Moderate,CompressionFlavor::VCA);check(same(before,g.bands[0]),"silent fallback");g.bands[0].source=ExternalBand;auto ext=g.bands[0];calibrateNamedModel(g,d,Strength::Moderate,CompressionFlavor::VCA);check(same(ext,g.bands[0]),"external untouched");
 std::cout<<"PASS R081 detector-domain calibration, intensity ordering, level translation and linked capture\n";
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
