#pragma once
#include <chrono>
#include <initializer_list>
#include <memory>
#include <cstdio>
#include <string>
#include <vector>
#include "Branding.h"
#include "UserPresets.h"
#include "../DSP/OutputReview.h"
namespace mb4ui {
using namespace iplug;using namespace iplug::igraphics;
// Porcelain cards, mint tiles, deep teal water, lemon and coral accents.
inline const IColor bg(255,185,220,216),panel(255,255,252,239),grid(255,191,218,213),ink(255,23,61,66),muted(255,54,89,92),accent(255,248,204,80),scColor(255,113,58,145),outColor(255,0,104,131),targetColor(255,23,75,117);
inline const IColor tub(255,255,255,251),tubGrid(100,197,216,217),foam(255,255,255,255),waterFill(48,24,158,191),tileGrout(255,235,246,238),tileAlt(255,204,232,224),rim(255,98,154,156);
inline const std::array<IColor,4> colors{{IColor(255,94,148,181),IColor(255,86,151,123),IColor(255,57,115,151),IColor(255,52,122,105)}};
inline const std::array<IColor,4> bandInk{{IColor(255,57,115,151),IColor(255,52,122,105),IColor(255,48,99,137),IColor(255,40,103,87)}};
inline constexpr float plotL=39,plotT=136,plotR=1001,plotB=470;
inline IText text(float size,const IColor& c=ink){return IText(size,c,"DuckText");}
inline void label(IGraphics& g,const IRECT& r,const char* s,float size=13,const IColor& c=ink){
  // Increase logical font size at every window scale. Fit long captions to
  // their available rectangle rather than clipping at narrow band counts.
  float wanted=std::min(size*1.26f,r.H()*.91f);IRECT measured(0,0,0,0);
  g.MeasureText(text(wanted,c),s,measured);const float w=measured.W();
  if(w>r.W()-4.f&&w>0.f)wanted*=std::max(1.f,r.W()-4.f)/w;
  g.DrawText(text(wanted,c),s,r);
}
// Fit the tile grid to each panel independently. The horizontal and vertical
// pitches may differ slightly; the outermost tiles meet the actual edge.
inline constexpr float porcelainPitch=8.f;
inline void porcelainTiles(IGraphics& g,const IRECT& r,bool rounded=false){
  const float w=r.W(),h=r.H();if(w<=0||h<=0)return;
  const float radius=rounded?std::min(3.f,std::min(w,h)*.5f):0.f;
  const IColor groutColor(255,225,222,211);
  if(rounded)g.FillRoundRect(groutColor,r,radius);else g.FillRect(groutColor,r);
  const int nx=std::max(1,int(std::lround(w/porcelainPitch))),ny=std::max(1,int(std::lround(h/porcelainPitch)));
  const float dx=w/nx,dy=h/ny,grout=std::min(.35f,std::min(dx,dy)*.10f);
  // Corner tiles are a single closed polygon, not stacks of half-pixel
  // rectangles. Only the four actual corner regions need curved clipping.
  auto tile=[&](const IColor& color,float l,float t,float rr,float bb){
    if(rr<=l||bb<=t)return;
    if(radius<=0.f||(t>=r.T+radius&&bb<=r.B-radius)||(l>=r.L+radius&&rr<=r.R-radius)){g.FillRect(color,IRECT(l,t,rr,bb));return;}
    // Clip the tile rectangle against the convex rounded panel polygon.
    // The 8 segments per corner are subpixel accurate at supported scales.
    using Point=std::array<float,2>;
    std::array<Point,48> vertices{},scratch{};int count=4;
    vertices[0]={l,t};vertices[1]={rr,t};vertices[2]={rr,bb};vertices[3]={l,bb};
    auto clip=[&](Point a,Point b){
      if(!count)return;int next=0;
      auto dist=[&](Point q){return (b[0]-a[0])*(q[1]-a[1])-(b[1]-a[1])*(q[0]-a[0]);};
      Point prev=vertices[count-1];float d0=dist(prev);
      for(int i=0;i<count;++i){Point cur=vertices[i];const float d1=dist(cur);
        if((d0>=0)!=(d1>=0)){const float f=d0/(d0-d1);scratch[next++]={prev[0]+f*(cur[0]-prev[0]),prev[1]+f*(cur[1]-prev[1])};}
        if(d1>=0)scratch[next++]=cur;prev=cur;d0=d1;
      }vertices=scratch;count=next;
    };
    const std::array<Point,4> center{{{r.R-radius,r.T+radius},{r.R-radius,r.B-radius},{r.L+radius,r.B-radius},{r.L+radius,r.T+radius}}};
    for(int corner=0;corner<4;++corner){
      auto point=[&](int i){const double angle=(corner-1)*mb4::pi*.5+i*mb4::pi/16.;return Point{center[corner][0]+radius*float(std::cos(angle)),center[corner][1]+radius*float(std::sin(angle))};};
      Point prev=point(0);for(int i=1;i<=8;++i){Point cur=point(i);clip(prev,cur);prev=cur;}
    }
    if(count<3)return;g.PathClear();g.PathMoveTo(vertices[0][0],vertices[0][1]);for(int i=1;i<count;++i)g.PathLineTo(vertices[i][0],vertices[i][1]);g.PathClose();g.PathFill(color);
  };
  for(int y=0;y<ny;++y)for(int x=0;x<nx;++x){
    const float l=x==0?r.L:r.L+x*dx+grout,t=y==0?r.T:r.T+y*dy+grout;
    const float rr=x==nx-1?r.R:r.L+(x+1)*dx-grout,bb=y==ny-1?r.B:r.T+(y+1)*dy-grout;
    const int shade=(x*17+y*31+(x+y)*7)%5;
    tile(IColor(255,255-shade,252-shade,239-shade),l,t,rr,bb);
  }
}
inline void plaque(IGraphics& g,const IRECT& r,const char* s,float size=13,const IColor& c=ink){porcelainTiles(g,r,true);label(g,r,s,size,c);}
// Shared, non-interactive tile surfaces are attached before their widgets.
// The native renderer redraws intersecting controls in attachment order.
class PorcelainSurface final:public IControl {
public:
  explicit PorcelainSurface(const IRECT& r):IControl(r){SetIgnoreMouse(true);}
  void Draw(IGraphics& g)override{porcelainTiles(g,mRECT);}
};
class PorcelainKnob final:public IVKnobControl {
  bool ownTiles;
public:
  template<class S> PorcelainKnob(const IRECT& r,int id,const char* caption,const S& style,bool own=true):IVKnobControl(r,id,caption,style.WithColor(kBG,IColor(0,255,252,239))),ownTiles(own){}
  void Draw(IGraphics& g)override{if(ownTiles)porcelainTiles(g,mRECT);IVKnobControl::Draw(g);}
};
class PorcelainToggle final:public IVToggleControl {
  bool ownTiles;
public:
  template<class S> PorcelainToggle(const IRECT& r,int id,const char* caption,const S& style,bool own=true):IVToggleControl(r,id,caption,style.WithColor(kBG,IColor(0,255,252,239))),ownTiles(own){}
  void Draw(IGraphics& g)override{if(ownTiles)porcelainTiles(g,mRECT);IVToggleControl::Draw(g);}
};
inline void line(IGraphics& g,const IColor& c,float x,float y,float xx,float yy,float w=1){g.DrawLine(c,x,y,xx,yy,nullptr,w);}
inline float reductionPosition(float db){db=std::clamp(db,0.f,120.f);return db<=24?.70f*db/24.f:.70f+.30f*(db-24)/96.f;}
inline int countOf(MB4Dynamics& p){return std::clamp(int(p.GetParam(BandCount)->Value()),1,4);}
inline std::array<double,3> crossOf(MB4Dynamics& p){return {p.GetParam(X1)->Value(),p.GetParam(X2)->Value(),p.GetParam(X3)->Value()};}
// Use the same host notification sequence for menu choices and learned settings.
inline bool writeParam(MB4Dynamics& p,int id,double value){auto* par=p.GetParam(id);const double norm=par->ToNormalized(std::clamp(value,par->GetMin(),par->GetMax()));
  p.BeginInformHostOfParamChangeFromUI(id);p.SendParameterValueFromUI(id,norm);p.EndInformHostOfParamChangeFromUI(id);
  p.SendParameterValueFromDelegate(id,par->GetNormalized(),true);return std::abs(par->GetNormalized()-norm)<.001;
}
inline void selectManualFocus(MB4Dynamics& p,int b){
  if(p.GetParam(fixedFocusIdx(b))->Value()!=0.||p.GetParam(manualFocusIdx(b))->Value()!=0.)return;
  const bool external=p.GetParam(idx(b,Detector))->Value()>=mb4::ExternalBand;
  writeParam(p,external?manualFocusIdx(b):fixedFocusIdx(b),1.);
}
inline mb4::Band bandOf(MB4Dynamics& p,int b){mb4::Band q;auto v=[&](int f){return p.GetParam(idx(b,f))->Value();};q.threshold=v(Threshold);q.ratio=v(Ratio);q.knee=v(Knee);q.range=v(Range);q.mix=v(Mix)/100.;q.source=int(v(Detector));q.bypass=v(Bypass)!=0;q.detail=p.GetParam(detailIdx(b))->Value()/100.;q.warmth=p.GetParam(warmthIdx(b))->Value()/100.;q.autoMakeup=p.GetParam(autoMakeupIdx(b))->Value()/100.;q.glue=p.GetParam(glueIdx(b))->Value();q.spectral=(q.source==mb4::InternalBand&&p.GetParam(wideIdx(b))->Value()==0.)||(q.source>=mb4::ExternalBand&&p.GetParam(spectralIdx(b))->Value()!=0);q.focus=p.GetParam(focusIdx(b,FocusEnable))->Value()!=0;q.manualFocus=p.GetParam(manualFocusIdx(b))->Value()!=0;q.fixedFocus=p.GetParam(fixedFocusIdx(b))->Value()!=0;q.focusHz=p.GetParam(focusIdx(b,FocusHz))->Value();q.focusQ=p.GetParam(focusIdx(b,FocusQ))->Value();q.focusDepth=p.GetParam(focusIdx(b,FocusDepth))->Value();q.focusWidth=p.GetParam(widthIdx(b))->Value();q.focusFlat=p.GetParam(shapeIdx(b))->Value()!=0;q.focusThreshold=p.GetParam(focusThresholdIdx(b))->Value();q.focusRatio=p.GetParam(focusRatioIdx(b))->Value();return q;}
// The graph's target marker should follow the applied algorithm, not the
// requested learning style. External and spectral detectors stay unchanged.
inline double displayTarget(double level,const mb4::Band& b,double master,int response){
  if(response!=mb4::MuResponse||b.source>=mb4::ExternalBand||mb4::spectralActive(b))return mb4::previewReduction(level,b,master);
  if(b.bypass)return 0.;
  return mb4::db(1.+std::clamp(master,0.,1.)*std::clamp(b.mix,0.,1.)*(mb4::amp(mb4::muCurve(level,b.threshold,b.ratio,b.knee,b.range))-1.));
}
struct Display {
  mb4::Spectrum fft;mb4::SpectrumFrame frame;std::array<float,mb4::Bins> spec{},sideSpec{},outputSpec{};mb4::MeterValues meters{};mb4::SpectralValues spectralGains{},internalCenters{};mb4::Quad glueGains{},makeupGains{};
  double rate=48000;unsigned seq=0,mask=0;bool valid=false,live=false,showSide=true,duplicate=false,showDucks=DuckPreference::load();std::filesystem::path duckPrefPath=DuckPreference::path();unsigned resetSeen=0,captureRoute=0,captureReset=0;bool captureContextKnown=false;using Clock=std::chrono::steady_clock;Clock::time_point last=Clock::now(),lastSpectrum=last;
  mb4::PeakProfile profile,longProfile;std::unique_ptr<mb4::LongSpectrum> longFFT;mb4::Guess guess,optionalGuess;unsigned token=0;bool optionalGuessReady=false;bool hasGuess=false,appliedGuess=false,editedDuringLearn=false,secondPass=false,internal=false,manualPending=false;std::array<double,NumParams> before{};std::array<double,3> proposed{};mb4::FocusPlan focusPlan{};int learnedCount=4;std::string learnStatus="Waiting for audio",presetName; IControl* strengthControl=nullptr;IControl* graphControl=nullptr;IControl* mainInstrumentControl=nullptr;IControl* sideInstrumentControl=nullptr;bool strengthVisible=false,sideInstrumentVisible=false,attached=false;
  mb4::ReviewCapture reviewCapture;std::unique_ptr<mb4::OutputReview> review;mb4::Guess softenedGuess,softenedExtras,conservativeGuess,conservativeExtras;unsigned reviewAttemptRevision=0;int reviewExtensions=0;double detailScale=1.;bool outputChecked=false,outputSafe=false,reviewPending=false;Clock::time_point reviewDeadline{};double reviewedRms=0.,reviewedPeak=0.;std::array<double,NumParams> reviewValues{};
  void clearReview(){review.reset();reviewCapture.release();longFFT.reset();detailScale=1.;outputChecked=outputSafe=reviewPending=false;reviewAttemptRevision=reviewCapture.revision;reviewExtensions=0;}
  // Per-instance safety: the global Auto Apply preference is not permission to
  // overwrite compression restored by a host or manually changed by the user.
  bool settingsKnown=false,settingsProtected=false;unsigned restoreSeen=0;
  std::array<double,NumParams> knownSettings{};std::array<int,4> internalRouteChoice{{-1,-1,-1,-1}},externalRouteChoice{{-1,-1,-1,-1}};bool replaceOldEdits=false;
  std::array<std::vector<IControl*>,4> controls;int shownCount=0;
  Display(){spec.fill(-120);sideSpec.fill(-120);outputSpec.fill(-120);}
  static std::array<double,NumParams> params(MB4Dynamics& p){std::array<double,NumParams> values{};for(int i=0;i<NumParams;++i)values[i]=p.GetParam(i)->Value();return values;}
  // Trim and oversampling are not learned settings. Color and limiter controls
  // can be written by named styles, so edits after arming must be protected.
  static bool compressionUnchanged(const std::array<double,NumParams>& a,const std::array<double,NumParams>& b){
    for(int i=0;i<NumParams;++i){if(i==Output||i==MasterMix||i==SaturationOS||i==MainInstrument||i==SideInstrument||i==CompressionStyle||(i>=AutoExtrasStart&&i<WideStart))continue;bool makeup=false;for(int k=0;k<4;++k)makeup|=i==idx(k,Makeup);if(makeup)continue;const double tolerance=i<3?.51:1e-5;if(std::abs(a[i]-b[i])>tolerance)return false;}return true;
  }
  // Consume host restoration on the main thread, not inside the decoder.
  bool observeRestore(MB4Dynamics& p){
    const auto generation=p.restoredState.load(std::memory_order_acquire);
    if(generation==restoreSeen)return false;
    restoreSeen=generation;replaceOldEdits=false;internalRouteChoice.fill(-1);externalRouteChoice.fill(-1);clearReview();captureContextKnown=false;p.learner.cancel();token=0;manualPending=false;secondPass=false;
    hasGuess=false;appliedGuess=false;editedDuringLearn=false;optionalGuessReady=false;guess={};optionalGuess={};focusPlan={};
    profile.clear();longProfile.clear();if(longFFT)longFFT->clear();
    settingsKnown=true;settingsProtected=true;knownSettings=params(p);p.learnAttempted=true;
    learnStatus="Session restored - Learn / relearn to change";return true;
  }
  void rearm(MB4Dynamics& p){observeRestore(p);settingsKnown=true;settingsProtected=false;knownSettings=params(p);p.learnAttempted=false;}
  void observeSettings(MB4Dynamics& p){
    if(observeRestore(p))return;
    const auto current=params(p);
    if(!settingsKnown){
      settingsKnown=true;
      for(int i=0;i<NumParams;++i)knownSettings[i]=p.GetParam(i)->GetDefault();
      // Band count alone is an allowed choice on a fresh instance. The learner
      // never changes it. All other restored settings (including trim) count.
      knownSettings[BandCount]=current[BandCount];
      for(int i=0;i<NumParams;++i){if((i>=AutoExtrasStart&&i<WideStart)||i==SaturationStyle||i==SaturationOS||i==PeakProtection||i==PeakAlgorithm||i==MainInstrument||i==SideInstrument||i==CompressionStyle)continue;const double tol=i<3?.51:1e-5;
        if(std::abs(knownSettings[i]-current[i])>tol){settingsProtected=true;break;}}
      if(!settingsProtected)knownSettings=current;
    }else if(!settingsProtected){
      if(!token&&!p.learnAttempted)knownSettings[BandCount]=current[BandCount];
      if(!compressionUnchanged(knownSettings,current))settingsProtected=true;
    }
    if(settingsProtected){
      if(token||review||reviewPending)editedDuringLearn=true;
      else if(!token&&!hasGuess){p.learnAttempted=true;learnStatus="Settings kept - Learn / relearn to change";}
    }
  }
  void detach(){attached=false;for(auto& v:controls)v.clear();shownCount=0;strengthControl=nullptr;graphControl=nullptr;mainInstrumentControl=nullptr;sideInstrumentControl=nullptr;strengthVisible=false;sideInstrumentVisible=false;}
  void syncCount(MB4Dynamics& p){if(!attached&&!strengthControl&&controls[0].empty())return;int n=countOf(p);if(n==shownCount)return;shownCount=n;for(int i=0;i<4;++i)for(auto* c:controls[i])c->Hide(i!=n-1);if(p.audition.load()>=n)p.audition.store(-1);}
  bool showSideInstrument(MB4Dynamics& p)const{if(p.externalSeen||mask)return true;for(int b=0;b<countOf(p);++b)if(p.GetParam(idx(b,Detector))->Value()>=mb4::ExternalBand)return true;return false;}
  bool awaitingGuidedSide(MB4Dynamics& p)const{
    bool externalRequested=false;for(int b=0;b<countOf(p);++b)externalRequested|=p.GetParam(idx(b,Detector))->Value()>=mb4::ExternalBand;
    return (p.externalSeen||(mask&&externalRequested))&&!sideSignal();
  }
  void syncStrength(MB4Dynamics& p){if(strengthControl&&strengthVisible!=p.autoApplyLearn){strengthVisible=p.autoApplyLearn;strengthControl->Hide(!strengthVisible);}const bool show=showSideInstrument(p);if(sideInstrumentControl&&show!=sideInstrumentVisible){sideInstrumentVisible=show;sideInstrumentControl->Hide(!show);}}
  bool sameGuidance(MB4Dynamics& p)const{return p.GetParam(PeakAlgorithm)->Value()==before[PeakAlgorithm]&&int(std::lround(p.GetParam(CompressionStyle)->Value()))==int(std::lround(before[CompressionStyle]))&&int(std::lround(p.GetParam(MainInstrument)->Value()))==int(std::lround(before[MainInstrument]))&&(internal||int(std::lround(p.GetParam(SideInstrument)->Value()))==int(std::lround(before[SideInstrument])));}
  void start(MB4Dynamics& p,bool explicitRequest=true){clearReview();if(explicitRequest){replaceOldEdits=false;rearm(p);}else if(settingsProtected)return;if(awaitingGuidedSide(p)){const bool replace=replaceOldEdits;cancel(p);replaceOldEdits=replace;hasGuess=false;appliedGuess=false;manualPending=explicitRequest&&!p.autoApplyLearn;p.learnAttempted=false;learnStatus="Waiting for selected sidechain trigger";return;}optionalGuessReady=false;optionalGuess={};manualPending=false;captureRoute=p.telemetry.routeVersion();captureReset=p.telemetry.resetVersion();captureContextKnown=true;internal=!p.externalSeen&&!sideSignal();p.learner.cancel();p.telemetry.popLatest(frame);mb4::LearnData stale;p.learner.take(stale);profile.clear();longProfile.clear();if(!longFFT)longFFT=std::make_unique<mb4::LongSpectrum>();longFFT->clear();guess={};focusPlan={};hasGuess=false;appliedGuess=false;editedDuringLearn=false;secondPass=false;before=params(p);proposed=crossOf(p);learnedCount=countOf(p);token=p.learner.start(internal);p.learnAttempted=true;learnStatus=internal?"Learning: main audio dynamics":"Learning: analyzing overlap / peaks";}
  void cancel(MB4Dynamics& p){replaceOldEdits=false;hasGuess=false;appliedGuess=false;clearReview();optionalGuessReady=false;captureContextKnown=false;manualPending=false;p.learner.cancel();token=0;secondPass=false;learnStatus="Learning canceled";}
  void requestRelearn(MB4Dynamics& p,const char* waiting,bool replace=false){cancel(p);rearm(p);replaceOldEdits=replace;if(live&&std::max(meters[0],meters[1])>mb4::amp(-75))start(p,false);else learnStatus=waiting;}
  bool sameLayout(MB4Dynamics& p)const{if(countOf(p)!=learnedCount)return false;auto x=crossOf(p);for(int i=0;i<3;++i)if(std::abs(x[i]-before[i])>.51)return false;return true;}
  // All three effects are included in every complete recommendation.
  // Legacy permission IDs remain in saved state but no longer gate learning.
  const mb4::GuessBand& extraBand(int b)const{return optionalGuessReady?optionalGuess.bands[b]:guess.bands[b];}
  bool externalSpectral(MB4Dynamics& p,int b)const{return externalRouteChoice[b]<0?(p.autoApplyLearn||p.GetParam(spectralIdx(b))->Value()!=0.):externalRouteChoice[b]!=0;}
  bool manualFocusKept(int b)const{return !replaceOldEdits&&before[focusIdx(b,FocusEnable)]!=0.&&(before[manualFocusIdx(b)]!=0.||before[fixedFocusIdx(b)]!=0.);}
  template<class Write> void recommendationWrites(MB4Dynamics& p,const mb4::Guess& core,const mb4::Guess& extrasGuess,double detailFactor,Write change,int& selected,int& focused)const{
    for(int i:mb4::boundaryIndices(learnedCount))if(i>=0)change(i,proposed[i]);
    int glueBands=0;for(int b=0;b<learnedCount;++b)if(core.bands[b].selected&&core.bands[b].glue>0.)++glueBands;
    const auto role=mb4::instrument(int(std::lround(before[MainInstrument])));
    const bool bus=role==mb4::Instrument::Drums||role==mb4::Instrument::MixBus||role==mb4::Instrument::Strings;
    // Modest coherence for internal multiband learning; deliberate external
    // separation takes precedence. Output review sees the same setting.
    if(internal&&glueBands>=2)change(GlueLink,bus?100.:50.);else if(replaceOldEdits)change(GlueLink,0.);
    // Conservative guided high-pass only when a conventional band is selected.
    // Frequency analysis remains raw; the output evaluator sees the same filter.
    bool conventional=false;for(int b=0;b<learnedCount;++b){const auto& q=core.bands[b];if(q.selected&&(internal?(q.source==mb4::InternalFull||q.wide):!externalSpectral(p,b)))conventional=true;}
    const auto trigger=mb4::instrument(int(std::lround(before[SideInstrument])));
    change(DetectorHP,conventional?mb4::recommendedDetectorHP(internal,role,trigger):0.);
    change(DetectorLP,0.);
    const auto flavor=mb4::compressionFlavor(int(before[CompressionStyle]));
    change(AppliedDynamics,internal?mb4::styleResponse(flavor):mb4::StandardResponse);
    change(AppliedSideDynamics,internal?mb4::StandardResponse:mb4::sideStyleResponse(flavor));
    // A learned limiter also uses the visible sample-peak guard, unless the
    // user already chose a ceiling. Other styles respect that output setting.
    if(internal&&mb4::limitingStyle(flavor)){
      if(p.GetParam(PeakProtection)->Value()==0.)change(PeakProtection,2);
      change(PeakAlgorithm,flavor==mb4::CompressionFlavor::TrueLimiting?1:0);
    }
    if(internal&&flavor!=mb4::CompressionFlavor::Adaptive)change(SaturationStyle,mb4::styleColor(flavor,int(p.GetParam(SaturationStyle)->Value())));
    for(int b=0;b<learnedCount;++b){const auto& q=core.bands[b];change(idx(b,Solo),0);const bool keep=manualFocusKept(b);if(!keep){change(manualFocusIdx(b),0);change(fixedFocusIdx(b),0);}else if((before[idx(b,Detector)]>=mb4::ExternalBand)!=(!internal)){
        // Preserve the manually chosen frequency/depth, not a static EQ mode
        // when the learned detector changes from internal to external.
        change(manualFocusIdx(b),!internal);change(fixedFocusIdx(b),internal);
      }if(internal)change(wideIdx(b),!q.selected||q.wide);else change(spectralIdx(b),externalSpectral(p,b)?1.:0.);const auto extras=mb4::extraWrites(internal?core.bands[b]:optionalGuessReady?extrasGuess.bands[b]:mb4::GuessBand{},true,{true,true,true});const int ids[]={glueIdx(b),autoMakeupIdx(b),warmthIdx(b)};for(int k=0;k<3;++k)if(extras[k].enabled)change(ids[k],extras[k].value);change(detailIdx(b),100.*detailFactor*(internal?mb4::styledDetail(q,p.strength,mb4::compressionFlavor(int(before[CompressionStyle]))):optionalGuessReady?mb4::externalDetailRecommendation(extrasGuess.bands[b],p.strength):0.));if(!q.selected){change(idx(b,Threshold),0);change(idx(b,Ratio),1);change(idx(b,Attack),10);change(idx(b,Release),100);change(idx(b,Knee),6);change(idx(b,Range),0);change(idx(b,Mix),100);change(idx(b,Mode),internal&&q.wide&&mb4::styleRms(flavor)?1.:0.);change(idx(b,Detector),internal?mb4::InternalBand:mb4::ExternalBand);if(!keep)change(focusIdx(b,FocusEnable),0);continue;}
      ++selected;change(idx(b,Threshold),q.threshold);change(idx(b,Ratio),q.ratio);change(idx(b,Attack),q.attack);change(idx(b,Release),q.release);change(idx(b,Knee),q.knee);change(idx(b,Range),q.range);change(idx(b,Detector),q.source);change(idx(b,Mode),internal&&q.wide&&mb4::styleRms(flavor)?1.:0.);change(idx(b,Mix),q.mix*100.);change(idx(b,Bypass),0);
      if(keep)continue;if(q.focus.hz>0){change(focusIdx(b,FocusHz),q.focus.hz);change(focusIdx(b,FocusQ),q.focus.q);change(focusIdx(b,FocusDepth),q.focus.depth);change(widthIdx(b),q.focus.width);change(shapeIdx(b),0);change(focusThresholdIdx(b),q.focus.threshold<=0.?q.focus.threshold:q.threshold);change(focusRatioIdx(b),q.ratio);change(focusIdx(b,FocusEnable),1);++focused;}else change(focusIdx(b,FocusEnable),0);}

  }
  mb4::Settings reviewSettings(MB4Dynamics& p,const mb4::Guess& core,const mb4::Guess& extras,double detailFactor){
    auto values=params(p);int selected=0,focused=0;recommendationWrites(p,core,extras,detailFactor,[&](int id,double v){values[id]=p.GetParam(id)->Constrain(v);},selected,focused);
    mb4::Settings s;s.count=learnedCount;s.cross={values[X1],values[X2],values[X3]};s.output=values[Output];s.masterMix=values[MasterMix]/100.;s.glueLink=values[GlueLink]/100.;s.detectorHP=values[DetectorHP];s.detectorLP=values[DetectorLP];s.saturationCharacter=int(values[SaturationStyle]);s.saturationOversampling=int(values[SaturationOS]);s.peakProtection=int(values[PeakProtection]);s.peakAlgorithm=int(values[PeakAlgorithm]);s.dynamicsResponse=int(values[AppliedDynamics]);s.sideDynamicsResponse=int(values[AppliedSideDynamics]);
    for(int b=0;b<s.count;++b){auto& a=s.band[b];auto v=[&](int f){return values[idx(b,f)];};a.threshold=v(Threshold);a.ratio=v(Ratio);a.attack=v(Attack);a.release=v(Release);a.knee=v(Knee);a.makeup=v(Makeup);a.range=v(Range);a.mix=v(Mix)/100.;a.source=int(v(Detector));a.rms=v(Mode)!=0;a.bypass=v(Bypass)!=0;a.solo=v(Solo)!=0;
      a.detail=values[detailIdx(b)]/100.;a.glue=values[glueIdx(b)];a.warmth=values[warmthIdx(b)]/100.;a.autoMakeup=values[autoMakeupIdx(b)]/100.;a.spectral=(a.source==mb4::InternalBand&&values[wideIdx(b)]==0.)||(a.source>=mb4::ExternalBand&&values[spectralIdx(b)]!=0.);a.focus=values[focusIdx(b,FocusEnable)]!=0.;a.manualFocus=values[manualFocusIdx(b)]!=0.;a.fixedFocus=values[fixedFocusIdx(b)]!=0.;a.focusHz=values[focusIdx(b,FocusHz)];a.focusQ=values[focusIdx(b,FocusQ)];a.focusDepth=values[focusIdx(b,FocusDepth)];a.focusWidth=values[widthIdx(b)];a.focusFlat=values[shapeIdx(b)]!=0.;a.focusThreshold=values[focusThresholdIdx(b)];a.focusRatio=values[focusRatioIdx(b)];}
    return s;
  }
  void finishRecommendation(MB4Dynamics& p){
    reviewCapture.release();longFFT.reset();
    observeSettings(p);if(!validateCaptureContext(p)||!hasGuess)return;
    editedDuringLearn|=!compressionUnchanged(before,params(p));
    if(p.autoApplyLearn&&!settingsProtected&&!editedDuringLearn&&(internal||mask)&&outputChecked&&outputSafe)apply(p);
    else learnStatus=editedDuringLearn?"Manual compression edits kept - guess ready":outputChecked&&!outputSafe?"Output review: caution - Apply recommendation manually":!outputChecked?"Output not checked - Apply recommendation manually":"Guess ready - Settings > Apply recommendation";
  }
  bool beginReview(MB4Dynamics& p){
    if(!reviewCapture.usable()||reviewCapture.revision==reviewAttemptRevision)return false;
    reviewAttemptRevision=reviewCapture.revision;
    reviewValues=params(p);const auto flavor=mb4::compressionFlavor(int(before[CompressionStyle]));
    // Learn dynamics independently of manual loudness staging. A hot master
    // trim or band makeup must not veto otherwise useful compression.
    auto neutralReview=[&](mb4::Settings s){s.output=0.;s.masterMix=1.;for(auto& b:s.band)b.makeup=0.;if(!internal||!mb4::limitingStyle(flavor))s.peakProtection=0;return s;};
    auto candidate=neutralReview(reviewSettings(p,guess,optionalGuess,1.));auto reference=candidate;reference.peakProtection=0;
    for(auto& b:reference.band){b.ratio=1.;b.range=0.;b.glue=b.autoMakeup=b.warmth=b.detail=0.;if(!b.manualFocus&&!b.fixedFocus)b.focus=false;}
    softenedGuess=guess;softenedExtras=optionalGuess;mb4::softenRecommendation(softenedGuess,softenedExtras,learnedCount,mb4::compressionFlavor(int(before[CompressionStyle])));
    auto softer=neutralReview(reviewSettings(p,softenedGuess,softenedExtras,.65));
    conservativeGuess=guess;conservativeExtras=optionalGuess;mb4::softenRecommendation(conservativeGuess,conservativeExtras,learnedCount,flavor,.25);
    auto conservative=neutralReview(reviewSettings(p,conservativeGuess,conservativeExtras,.25));
    review=std::make_unique<mb4::OutputReview>(std::move(reviewCapture),reference,candidate,softer,!internal,p.strength,flavor,conservative);if(!review->usable()){reviewCapture=review->takeCapture();review.reset();return false;}reviewCapture.clear();reviewPending=false;learnStatus="Learning: checking processed audio";return true;
  }
  void apply(MB4Dynamics& p){if(observeRestore(p)||!validateCaptureContext(p)||!hasGuess||review||reviewPending)return;if(!sameLayout(p)||!sameGuidance(p)){hasGuess=false;learnStatus="Layout or instrument changed - relearn";return;}
    // A new hand-placed cut may belong to a different crossover layout than
    // the captured recommendation. Never erase it, even on explicit Apply.
    for(int b=0;b<learnedCount;++b)if(!manualFocusKept(b)&&p.GetParam(focusIdx(b,FocusEnable))->Value()!=0.&&(p.GetParam(manualFocusIdx(b))->Value()!=0.||p.GetParam(fixedFocusIdx(b))->Value()!=0.)){
      const int ids[]={focusIdx(b,FocusEnable),focusIdx(b,FocusHz),focusIdx(b,FocusQ),focusIdx(b,FocusDepth),manualFocusIdx(b),fixedFocusIdx(b),widthIdx(b),shapeIdx(b),focusThresholdIdx(b),focusRatioIdx(b)};
      bool newCut=!replaceOldEdits;for(int id:ids)newCut|=std::abs(p.GetParam(id)->Value()-before[id])>1e-5;
      if(newCut){hasGuess=false;learnStatus="Manual focus added or changed - relearn to preserve cut";return;}}

    int changed=0,failed=0,selected=0,focused=0;auto change=[&](int id,double value){const double old=p.GetParam(id)->Value();if(!writeParam(p,id,value))++failed;if(std::abs(old-p.GetParam(id)->Value())>.00001)++changed;};
    recommendationWrites(p,guess,optionalGuess,detailScale,change,selected,focused);

    p.SendCurrentParamValuesFromDelegate();before=params(p);knownSettings=before;settingsKnown=true;appliedGuess=failed==0;if(!failed)replaceOldEdits=false;if(failed)settingsProtected=true;char t[128];std::snprintf(t,sizeof(t),"Applied %d bands / %d changes / %d focus%s%s",selected,changed,focused,failed?" - check host values":"",p.GetParam(MasterMix)->Value()<1?" - Master Mix is 0":"");learnStatus=t;
  }
  void sourceChanged(MB4Dynamics& p){manualPending|=(bool(review)||reviewPending)&&!p.autoApplyLearn;clearReview();optionalGuessReady=false;captureContextKnown=false;manualPending|=token&&!p.autoApplyLearn;p.learner.cancel();token=0;secondPass=false;hasGuess=false;appliedGuess=false;profile.clear();longProfile.clear();if(longFFT)longFFT->clear();p.learnAttempted=settingsProtected;learnStatus=settingsProtected?"Settings kept - Learn / relearn to change":"Source changed - waiting for audio";}
  // Capture and cached recommendations belong to one audio context. Check at
  // every consumption site, not only on graph polling (transport can stop
  // between an idle tick and a menu action).
  bool validateCaptureContext(MB4Dynamics& p){
    if(!captureContextKnown)return true;
    if(captureRoute==p.telemetry.routeVersion()&&captureReset==p.telemetry.resetVersion())return true;
    const bool routeChanged=captureRoute!=p.telemetry.routeVersion();
    if(token||review||reviewPending||routeChanged){
      const bool currentEdit=editedDuringLearn||(token&&!compressionUnchanged(before,params(p)));
      const bool edited=settingsProtected||currentEdit;
      if(edited)settingsProtected=true;
      sourceChanged(p);
      if(edited){manualPending=false;p.learnAttempted=true;learnStatus="Manual edits retained after audio change";}
    }else{
      clearReview();captureContextKnown=false;hasGuess=false;appliedGuess=false;optionalGuessReady=false;profile.clear();longProfile.clear();if(longFFT)longFFT->clear();
      learnStatus="Audio reset - previous settings kept";
    }
    return false;
  }
  void updateLearn(MB4Dynamics& p){observeSettings(p);if(!validateCaptureContext(p))return;if(reviewPending){editedDuringLearn|=!compressionUnchanged(before,params(p));if(!sameLayout(p)||!sameGuidance(p)){const bool hintOnly=sameLayout(p)&&!sameGuidance(p);cancel(p);hasGuess=false;if(hintOnly&&p.autoApplyLearn&&!settingsProtected)p.learnAttempted=false;learnStatus=hintOnly?"Instrument hint changed - waiting for audio":"Layout changed - relearn";return;}if(reviewCapture.usable()&&beginReview(p))return;if(Clock::now()>=reviewDeadline){if(p.autoApplyLearn&&!settingsProtected&&!editedDuringLearn&&live&&reviewExtensions<2){++reviewExtensions;reviewDeadline=Clock::now()+std::chrono::seconds(6);learnStatus=internal?"Learning: retrying audio review":"Learning: waiting for overlapping trigger";return;}reviewPending=false;reviewCapture.release();finishRecommendation(p);return;}return;}if(review){editedDuringLearn|=!compressionUnchanged(before,params(p));if(!sameLayout(p)||!sameGuidance(p)){const bool hintOnly=sameLayout(p)&&!sameGuidance(p);cancel(p);hasGuess=false;if(hintOnly&&p.autoApplyLearn&&!settingsProtected)p.learnAttempted=false;learnStatus=hintOnly?"Instrument hint changed - waiting for audio":"Layout changed - relearn";return;}if(!review->advance())return;if(!compressionUnchanged(reviewValues,params(p))||reviewValues[SaturationOS]!=p.GetParam(SaturationOS)->Value()){editedDuringLearn=true;review.reset();outputChecked=false;finishRecommendation(p);return;}if(review->usable()&&!review->chosen().finite){review.reset();hasGuess=false;learnStatus="Output review: invalid candidate - relearn";return;}outputChecked=review->usable();outputSafe=review->acceptable();if(outputChecked){reviewedRms=review->chosen().rmsDb()-review->reference().rmsDb();reviewedPeak=review->chosen().peakDb();if(review->chosenStage()==3){guess=conservativeGuess;optionalGuess=conservativeExtras;detailScale=.25;}else if(review->softened()){guess=softenedGuess;optionalGuess=softenedExtras;detailScale=.65;}}review.reset();finishRecommendation(p);return;}if(!token){if(hasGuess&&!appliedGuess&&(!sameLayout(p)||!sameGuidance(p))){hasGuess=false;learnStatus="Band layout changed - relearn";}if(live&&std::max(meters[0],meters[1])>mb4::amp(-75)){if(!settingsProtected&&(p.autoApplyLearn||manualPending)&&!p.learnAttempted&&(!p.externalSeen||sideSignal())&&!awaitingGuidedSide(p))start(p,false);}return;}
    const auto current=params(p);editedDuringLearn|=!compressionUnchanged(before,current);if(!sameLayout(p)||!sameGuidance(p)){const bool hintOnly=sameLayout(p)&&!sameGuidance(p);cancel(p);hasGuess=false;if(hintOnly&&p.autoApplyLearn&&!settingsProtected)p.learnAttempted=false;learnStatus=hintOnly?"Instrument hint changed - waiting for audio":"Layout changed - relearn";return;}
    mb4::LearnData result;if(p.learner.take(result)&&result.token==token){if(!validateCaptureContext(p))return;const bool useLong=(!secondPass||internal)&&longProfile.frames>=3;const auto* signalSpectrum=useLong&&longProfile.rate>0.&&longProfile.frames*double(longProfile.fftSize())>=longProfile.rate?&longProfile:&profile;const auto mainRole=mb4::instrument(int(std::lround(before[MainInstrument]))),sideRole=mb4::instrument(int(std::lround(before[SideInstrument])));
      const auto flavor=mb4::compressionFlavor(int(before[CompressionStyle]));const bool named=flavor!=mb4::CompressionFlavor::Adaptive;
      const auto calibration=named?mb4::Strength::Moderate:mb4::internalCalibrationStrength(p.strength);
      if(internal){guess=mb4::recommendProfiledInternal(result,learnedCount,calibration,signalSpectrum,proposed);for(auto& q:guess.bands){q.wide=true;q.detectorCorrection=0.;}}if(useLong)profile=std::move(longProfile);if(!internal){guess=mb4::recommend(result,&profile,proposed,learnedCount);if(named)mb4::refineNamedExternalTiming(guess,result,learnedCount);mb4::adjustStrength(guess,p.strength,named);}hasGuess=guess.status==mb4::GuessStatus::Ready;
      if(!validateCaptureContext(p))return;
      p.learner.cancel();token=0;
      if(!hasGuess){longFFT.reset();reviewCapture.release();profile=mb4::PeakProfile{};longProfile=mb4::PeakProfile{};if(p.autoApplyLearn&&!editedDuringLearn&&guess.status==mb4::GuessStatus::NoSignal)p.learnAttempted=false;learnStatus=guess.status==mb4::GuessStatus::NoSignal?"Not enough audio - relearn":"No useful spectral overlap";return;}
      if(!validateCaptureContext(p))return;
      if(!secondPass){auto candidate=mb4::proposeCross(profile,guess,proposed,learnedCount);for(int b=0;b<learnedCount;++b)if(manualFocusKept(b)){candidate=proposed;break;}if(!internal){focusPlan=mb4::planFocus(profile,guess,candidate,learnedCount);mb4::adjustFocusStrength(focusPlan,p.strength,named);mb4::guideFocusPlan(focusPlan,mainRole,sideRole);mb4::lightAutomaticFocus(focusPlan,p.strength);for(int b=0;b<learnedCount;++b)if(manualFocusKept(b)||!externalSpectral(p,b))focusPlan[b]={};}bool any=false;for(auto& f:focusPlan)any|=f.hz>0;if(candidate!=proposed||any){proposed=candidate;secondPass=true;hasGuess=false;if(internal){p.telemetry.popLatest(frame);profile.clear();longProfile.clear();if(longFFT)longFFT->clear();}reviewCapture.clear();token=p.learner.start(proposed,focusPlan,internal);learnStatus="Learning: calibrating crossovers / focus";return;}}
      if(internal){mb4::guideInternal(guess,mainRole,calibration);if(!named)mb4::strengthenInternal(guess,p.strength);}
      else{mb4::guideExternal(guess,mainRole,sideRole,p.strength,&profile,proposed,learnedCount);if(secondPass)mb4::calibrateFocus(guess,result,focusPlan,learnedCount,true);for(int b=0;b<learnedCount;++b)if(externalSpectral(p,b))mb4::calibrateLiveSidePeaks(guess,result,b,p.strength);}
      if(!internal){optionalGuess=mb4::recommendMainExtras(result,learnedCount,p.strength,&profile,proposed);mb4::coordinateGuidedExternal(guess,optionalGuess,mainRole,sideRole,p.strength,learnedCount);mb4::coordinateExternalBudget(guess,optionalGuess,learnedCount);mb4::recommendExternalMix(guess,optionalGuess,mainRole,sideRole,p.strength,learnedCount,named);optionalGuessReady=optionalGuess.status==mb4::GuessStatus::Ready;}
      mb4::applyCompressionFlavor(guess,p.strength,flavor,!internal,(!internal&&optionalGuessReady)?&optionalGuess:nullptr);
      if(internal&&named)mb4::calibrateNamedModel(guess,result,p.strength,flavor);
      if(internal)for(int b=0;b<learnedCount;++b){auto& q=guess.bands[b];const bool peaks=internalRouteChoice[b]<0?mb4::prefersInternalPeaks(flavor):internalRouteChoice[b]==0;
        if(peaks)mb4::calibrateInternalPeaks(q,result,b,p.strength,flavor);
        else if(q.selected){q.wide=true;q.detectorCorrection=0.;}}

      longFFT.reset();profile=mb4::PeakProfile{};longProfile=mb4::PeakProfile{};
      if(!beginReview(p)){reviewPending=true;reviewDeadline=Clock::now()+std::chrono::seconds(6);learnStatus="Learning: waiting for contiguous audio to check output";}
    }else{char t[96];std::snprintf(t,sizeof(t),"Learning %s: %d%%",secondPass?"crossovers / focus":internal?"main audio dynamics":"sidechain peaks",p.learner.percent());learnStatus=t;}}
  void poll(MB4Dynamics& p){auto& t=p.telemetry;auto now=Clock::now();auto s=t.meters(meters);if(s!=seq){seq=s;last=now;live=true;}if(now-last>std::chrono::milliseconds(500)){meters.fill(0);live=false;}
    validateCaptureContext(p);duplicate=t.duplicateSide();if(attached){spectralGains=t.spectralGains();internalCenters=t.internalCenters();glueGains=t.glueGains();makeupGains=t.makeupGains();}
    if(!t.transportRunning()){live=false;valid=false;mask=0;meters.fill(0);spec.fill(-120);sideSpec.fill(-120);outputSpec.fill(-120);t.popLatest(frame);return;}
    mask=live?t.sideChannels():0;
    const unsigned route=t.routeVersion(), epoch=t.resetVersion();if(epoch!=resetSeen){resetSeen=epoch;valid=false;spec.fill(-120);sideSpec.fill(-120);outputSpec.fill(-120);if(longFFT)longFFT->clear();}
    if(p.sourceWatch.observeRoute(route)){p.externalSeen=false;sourceChanged(p);}
    if(live&&sideSignal()&&!p.externalSeen){p.externalSeen=true;if(p.autoApplyLearn||token||review||reviewPending)sourceChanged(p);}
    for(int n=0;n<8&&t.popNext(frame);++n){if(frame.routeGeneration!=route||frame.resetGeneration!=epoch)continue;if(token||reviewPending)reviewCapture.append(frame);if(!attached&&!(mask&&(p.autoApplyLearn||token))&&!(token&&internal))continue;std::array<float,mb4::Bins> next{};const bool needMain=attached||(token&&(!secondPass||internal));if(needMain)next=fft.analyze(frame);std::array<float,mb4::Bins> side{};if(mask)side=fft.analyze(frame,true);else side.fill(-160);if(p.autoApplyLearn&&mask&&p.sourceWatch.observeSpectrum(side,frame.rate)&&!token&&!review&&!reviewPending)sourceChanged(p);if(token&&(!secondPass||internal)){profile.add(next,internal?next:side,frame.rate);if(longFFT&&longFFT->append(frame,internal)){auto main=longFFT->main();if(internal)longProfile.add(main,main,frame.rate);else longProfile.add(main,longFFT->side(),frame.rate);} }if(needMain)spec=next;sideSpec=side;if(attached)outputSpec=fft.analyzeOutput(frame);rate=frame.rate;valid=true;lastSpectrum=now;}
    if(!mask)sideSpec.fill(-120);
    if(now-lastSpectrum>std::chrono::milliseconds(500)){spec.fill(-120);sideSpec.fill(-120);outputSpec.fill(-120);valid=false;}
  }
  void pump(MB4Dynamics& p){observeSettings(p);poll(p);updateLearn(p);p.telemetry.setAnalysisFramesRequested(token||reviewPending||(mask&&p.autoApplyLearn));syncCount(p);syncStrength(p);if(graphControl)graphControl->SetDirty(false); }
  bool sideSignal()const{return mask&&std::max(meters[8],meters[9])>mb4::amp(-90);}
};
class Graph final:public IControl {
  MB4Dynamics& plug;Display& d;
  IBitmap duck,bubble;BubbleMotion bubbles;std::array<DuckMotion,4> riders{};Display::Clock::time_point lastDuck=Display::Clock::now();
  int active=-1,menuBand=-1,focusDrag=-1,widthDrag=-1;double menuHz=1000,dragHz=0,dragDepth=0,dragWidth=0;float downX=0,downY=0;
  static constexpr std::array<double,8> widths{0,.125,.25,.5,.75,1,1.5,2};
  template<class M> static auto middle(const M& m,int)->decltype(bool(m.M)){return m.M;}
  template<class M> static bool middle(const M&,long){return false;}
  static constexpr std::array<double,21> focusThresholds{-120,-114,-108,-102,-96,-90,-84,-78,-72,-66,-60,-54,-48,-42,-36,-30,-24,-18,-12,-6,0};
  static constexpr std::array<double,10> focusRatios{1,1.5,2,3,4,6,8,12,16,20};
  static constexpr std::array<double,7> qs{.5,1,2,3,4,8,12};
  static constexpr std::array<double,19> depths{3,6,9,12,15,18,24,30,36,42,48,54,60,70,80,90,100,110,120};
  double center(int b)const{return mb4::focusCenter(plug.GetParam(focusIdx(b,FocusHz))->Value(),crossOf(plug),countOf(plug),b,d.rate);}
  void focusMenu(float x,float y){menuHz=mb4::graphFrequency((x-mRECT.L)/mRECT.W());menuBand=mb4::bandAt(menuHz,crossOf(plug),countOf(plug));auto q=bandOf(plug,menuBand);auto& menu=GetUI()->GetPromptMenu();menu.Clear();char name[96];std::snprintf(name,sizeof(name),"Band %d: focus at %.0f Hz",menuBand+1,menuHz);menu.AddItem(new IPopupMenu::Item(name,0,701),-1);menu.AddItem(new IPopupMenu::Item(q.focus?"Disable Focus":"Enable Focus",0,702),-1);
    auto* qm=new IPopupMenu();auto* dm=new IPopupMenu();for(int i=0;i<7;++i){char t[24];std::snprintf(t,sizeof(t),"Q %.2g",qs[i]);qm->AddItem(new IPopupMenu::Item(t,std::abs(q.focusQ-qs[i])<.01?IPopupMenu::Item::kChecked:0,710+i),-1);}for(int i=0;i<int(depths.size());++i){char t[24];std::snprintf(t,sizeof(t),"%.0f dB",depths[i]);dm->AddItem(new IPopupMenu::Item(t,std::abs(q.focusDepth-depths[i])<.01?IPopupMenu::Item::kChecked:0,720+i),-1);}menu.AddItem(new IPopupMenu::Item("Focus Q",qm),-1);menu.AddItem(new IPopupMenu::Item(q.fixedFocus?"Fixed cut depth":"Requested extra depth",dm),-1);auto* wm=new IPopupMenu();for(int i=0;i<int(widths.size());++i){char t[40];if(i==0)std::snprintf(t,sizeof(t),"Original bell (zero width)");else std::snprintf(t,sizeof(t),"%.3g octaves",widths[i]);wm->AddItem(new IPopupMenu::Item(t,std::abs(q.focusWidth-widths[i])<.006?IPopupMenu::Item::kChecked:0,750+i),-1);}menu.AddItem(new IPopupMenu::Item("Valley width",wm),-1);auto* sm=new IPopupMenu();sm->AddItem(new IPopupMenu::Item("Rounded valley",!q.focusFlat?IPopupMenu::Item::kChecked:0,770),-1);sm->AddItem(new IPopupMenu::Item("Flat bottom",q.focusFlat?IPopupMenu::Item::kChecked:0,771),-1);menu.AddItem(new IPopupMenu::Item("Focus shape",sm),-1);
    auto* tm=new IPopupMenu();auto* rm=new IPopupMenu();char title[64];
    for(int i=0;i<int(focusThresholds.size());++i){char t[32];std::snprintf(t,sizeof(t),"%.0f dB",focusThresholds[i]);tm->AddItem(new IPopupMenu::Item(t,std::abs(q.focusThreshold-focusThresholds[i])<.05?IPopupMenu::Item::kChecked:0,800+i),-1);}
    for(int i=0;i<int(focusRatios.size());++i){char t[32];std::snprintf(t,sizeof(t),"%.1f:1",focusRatios[i]);rm->AddItem(new IPopupMenu::Item(t,std::abs(q.focusRatio-focusRatios[i])<.05?IPopupMenu::Item::kChecked:0,830+i),-1);}
    std::snprintf(title,sizeof(title),"Focus threshold (%.1f dB)",q.focusThreshold);menu.AddItem(new IPopupMenu::Item(title,tm),-1);
    std::snprintf(title,sizeof(title),"Focus ratio (%.1f:1)",q.focusRatio);menu.AddItem(new IPopupMenu::Item(title,rm),-1);
    menu.AddItem(new IPopupMenu::Item("Copy band threshold and ratio to focus",0,850),-1);auto* modes=new IPopupMenu();
    modes->AddItem(new IPopupMenu::Item("Dynamic ducking (full source)",q.manualFocus&&!q.fixedFocus?IPopupMenu::Item::kChecked:0,851),-1);
    modes->AddItem(new IPopupMenu::Item("Fixed frequency cut",q.fixedFocus?IPopupMenu::Item::kChecked:0,852),-1);
    modes->AddItem(new IPopupMenu::Item("Calibrated / frequency-local",!q.manualFocus&&!q.fixedFocus?IPopupMenu::Item::kChecked:0,853),-1);
    menu.AddItem(new IPopupMenu::Item(q.fixedFocus?"Focus mode: Fixed cut":q.manualFocus?"Focus mode: Dynamic":"Focus mode: Calibrated",modes),-1);GetUI()->CreatePopupMenu(*this,menu,IRECT(x,y,x+1,y+1));}

  float px(double hz)const{return mRECT.L+float(mb4::graphPosition(hz))*mRECT.W();}
  float py(double db)const{return mRECT.B-24-float(waterPosition(db))*(mRECT.H()-42);}
  float sy(double db)const{return mRECT.T+18+float(triggerPosition(db))*(mRECT.H()-42);}
  float focusY(double depth)const{return mRECT.T+61+float(std::clamp(depth/mb4::maxFocusDepth,0.,1.))*(mRECT.H()-87);}
  int hitFocus(float x,float y)const{int best=-1;float dist=18;for(int b=0;b<countOf(plug);++b){const auto q=bandOf(plug,b);if(!q.focus)continue;const float d=std::hypot(x-px(center(b)),y-focusY(q.focusDepth));if(d<dist){dist=d;best=b;}}return best;}
  void send(int id,double value){auto* p=plug.GetParam(id);plug.SendParameterValueFromUI(id,p->ToNormalized(std::clamp(value,p->GetMin(),p->GetMax())));plug.SendParameterValueFromDelegate(id,p->GetNormalized(),true);}
  void drag(float x,float y){if(widthDrag>=0){send(widthIdx(widthDrag),dragWidth+(downY-y)*mb4::maxFocusWidth/120.);return;}if(focusDrag>=0){const int b=focusDrag;if(x!=downX||y!=downY)selectManualFocus(plug,b);const double f=mb4::graphFrequency(mb4::graphPosition(dragHz)+(x-downX)/mRECT.W());const double depth=dragDepth+(y-downY)*mb4::maxFocusDepth/(mRECT.H()-87);if(x!=downX||std::abs(plug.GetParam(focusIdx(b,FocusHz))->Value()-dragHz)>.01)send(focusIdx(b,FocusHz),mb4::focusCenter(f,crossOf(plug),countOf(plug),b,d.rate));if(y!=downY||std::abs(plug.GetParam(focusIdx(b,FocusDepth))->Value()-dragDepth)>.01)send(focusIdx(b,FocusDepth),depth);return;}if(active>=0)send(active,mb4::graphFrequency((x-mRECT.L)/mRECT.W()));}

public:
  Graph(const IRECT& r,MB4Dynamics& p,Display& v,const IBitmap& art,const IBitmap& soap):IControl(r),plug(p),d(v),duck(art),bubble(soap){}
  bool IsDirty() override {return true;}
  void OnMouseDown(float x,float y,const IMouseMod& m) override {if(m.R){focusMenu(x,y);return;}if(middle(m,0)||(m.L&&m.S)){int b=hitFocus(x,y);if(b<0){b=mb4::bandAt(mb4::graphFrequency((x-mRECT.L)/mRECT.W()),crossOf(plug),countOf(plug));if(!bandOf(plug,b).focus||std::abs(x-px(center(b)))>30)return;}widthDrag=b;downY=y;dragWidth=plug.GetParam(widthIdx(b))->Value();plug.BeginInformHostOfParamChangeFromUI(widthIdx(b));return;}if(!m.L)return;active=-1;focusDrag=hitFocus(x,y);if(focusDrag>=0){downX=x;downY=y;dragHz=center(focusDrag);dragDepth=plug.GetParam(focusIdx(focusDrag,FocusDepth))->Value();plug.BeginInformHostOfParamChangeFromUI(focusIdx(focusDrag,FocusHz));plug.BeginInformHostOfParamChangeFromUI(focusIdx(focusDrag,FocusDepth));return;}float distance=1e9;
    for(int j:mb4::boundaryIndices(countOf(plug))){if(j<0)continue;float a=std::abs(x-px(plug.GetParam(j)->Value()));if(a<distance){distance=a;active=j;}}if(distance>24)active=-1;if(active>=0)plug.BeginInformHostOfParamChangeFromUI(active);}
  void OnPopupMenuSelection(IPopupMenu* menu,int) override{if(!menu||menuBand<0||menuBand>=countOf(plug))return;auto* item=menu->GetChosenItem();if(!item)return;const int tag=item->GetTag(),b=menuBand;if(tag==701){selectManualFocus(plug,b);writeParam(plug,focusIdx(b,FocusHz),menuHz);writeParam(plug,focusIdx(b,FocusEnable),1);}else if(tag==702){if(!bandOf(plug,b).focus)selectManualFocus(plug,b);writeParam(plug,focusIdx(b,FocusEnable),!bandOf(plug,b).focus);}else if(tag>=710&&tag<717)writeParam(plug,focusIdx(b,FocusQ),qs[tag-710]);else if(tag>=720&&tag<720+int(depths.size())){selectManualFocus(plug,b);writeParam(plug,focusIdx(b,FocusDepth),depths[tag-720]);}else if(tag>=750&&tag<750+int(widths.size()))writeParam(plug,widthIdx(b),widths[tag-750]);else if(tag==770||tag==771)writeParam(plug,shapeIdx(b),tag-770);else if(tag>=800&&tag<800+int(focusThresholds.size()))writeParam(plug,focusThresholdIdx(b),focusThresholds[tag-800]);else if(tag>=830&&tag<830+int(focusRatios.size()))writeParam(plug,focusRatioIdx(b),focusRatios[tag-830]);else if(tag>=851&&tag<=853){writeParam(plug,manualFocusIdx(b),tag==851);writeParam(plug,fixedFocusIdx(b),tag==852);writeParam(plug,focusIdx(b,FocusEnable),1);}else if(tag==850){auto q=bandOf(plug,b);writeParam(plug,focusThresholdIdx(b),q.threshold);writeParam(plug,focusRatioIdx(b),q.ratio);}SetDirty(false);}
  void OnMouseDrag(float x,float y,float,float,const IMouseMod&) override {drag(x,y);}
  void OnMouseWheel(float x,float y,const IMouseMod&,float delta) override {if(!std::isfinite(delta)||delta==0)return;int b=hitFocus(x,y);if(b<0){b=mb4::bandAt(mb4::graphFrequency((x-mRECT.L)/mRECT.W()),crossOf(plug),countOf(plug));if(!bandOf(plug,b).focus||std::abs(x-px(center(b)))>30)return;}auto q=bandOf(plug,b);writeParam(plug,focusIdx(b,FocusQ),std::clamp(q.focusQ*std::pow(1.15,std::clamp(double(delta),-12.,12.)),.35,12.));SetDirty(false);}
  void OnMouseUp(float,float,const IMouseMod&) override {if(active>=0)plug.EndInformHostOfParamChangeFromUI(active);if(focusDrag>=0){plug.EndInformHostOfParamChangeFromUI(focusIdx(focusDrag,FocusHz));plug.EndInformHostOfParamChangeFromUI(focusIdx(focusDrag,FocusDepth));}if(widthDrag>=0)plug.EndInformHostOfParamChangeFromUI(widthIdx(widthDrag));active=-1;focusDrag=-1;widthDrag=-1;}
  void Draw(IGraphics& g) override {
    const int count=countOf(plug);const auto boundaries=mb4::boundaryIndices(count);const auto cross=crossOf(plug);float a=mRECT.L;
    std::array<double,4> target{};std::array<mb4::Band,4> bands{};
    for(int j=0;j<count;++j){float b=j==count-1?mRECT.R:px(cross[boundaries[j]]);bands[j]=bandOf(plug,j);const auto& q=bands[j];target[j]=displayTarget(mb4::db(d.meters[10+j]),q,plug.GetParam(MasterMix)->Value()/100.,int(plug.GetParam(AppliedDynamics)->Value()));if(!d.live||mb4::spectralActive(q))target[j]=0;else if(!q.bypass)target[j]+=mb4::db(1.+q.mix*plug.GetParam(MasterMix)->Value()/100.*(mb4::amp(d.glueGains[j])-1.));
      const bool ext=q.source>=mb4::ExternalBand;float y=ext?sy(q.threshold):py(q.threshold);line(g,ext?scColor:colors[j],a,y,b,y,1.5f);if(d.live){const double detectorDb=mb4::db(d.meters[10+j]);float dy=ext?sy(detectorDb):py(detectorDb);g.FillCircle(ext?scColor:colors[j],(a+b)*.5f,dy,3.5f);}
      a=b;}
    for(int db:{-120,-90,-60,-30,0})line(g,tubGrid,mRECT.L,py(db),mRECT.R,py(db));
    for(int hz:{20,50,100,200,500,1000,2000,5000,10000,20000}){float x=px(hz);if(hz==100||hz==1000||hz==10000)line(g,tubGrid,x,mRECT.T+18,x,mRECT.B-24);}
    struct DrawCell{double center,cut;};std::array<std::array<DrawCell,mb4::spectralCells>,4> drawCells{};std::array<int,4> drawCounts{};
    if(d.live)for(int i=0;i<mb4::spectralCells;++i){if(d.spectralGains[i]==0.)continue;const double hz=mb4::spectralHz(i);const int b=mb4::bandAt(hz,cross,count);if(!mb4::spectralActive(bands[b]))continue;drawCells[b][drawCounts[b]++]={bands[b].source==mb4::InternalBand&&d.internalCenters[i]>0?d.internalCenters[i]:hz,d.spectralGains[i]};}
    const double graphMix=plug.GetParam(MasterMix)->Value()/100.;
    auto response=[&](double f){const int b=mb4::bandAt(f,cross,count);double v=target[b];if(d.live&&mb4::spectralActive(bands[b])){double local=d.glueGains[b];for(int i=0;i<drawCounts[b];++i){const auto& c=drawCells[b][i];local+=mb4::spectralResponse(f,c.center,c.cut,d.rate,bands[b].source==mb4::InternalBand);}const auto& q=bands[b];if(!q.bypass)v+=mb4::db(1.+q.mix*graphMix*(mb4::amp(local)-1.));}if(d.live)for(int j=0;j<count;++j)if(bands[j].focus&&d.meters[14+j]!=0.)v+=mb4::shapedFocusResponse(f,center(j),bands[j].focusQ,bands[j].focusWidth,-d.meters[14+j],d.rate,bands[j].focusFlat);return v;};
    auto now=Display::Clock::now();float dt=std::chrono::duration<float>(now-lastDuck).count();lastDuck=now;
    bubbles.advance(d.valid&&d.live,dt);
    // Measured input and output traces remain exact; foam is decorative.
    auto sampleAt=[&](const std::array<float,mb4::Bins>& spectrum,double f){double k=std::clamp(f*mb4::FFTSize/d.rate,0.,double(mb4::Bins-1));int lo=int(k),hi=std::min(lo+1,mb4::Bins-1);return float(spectrum[lo]+(k-lo)*(spectrum[hi]-spectrum[lo]));};
    auto trace=[&](const std::array<float,mb4::Bins>& spectrum,const IColor& color,float width,int kind){
      bool first=true;float lastX=mRECT.L;g.PathClear();
      for(int x=0;x<=int(mRECT.W());++x){double f=mb4::graphFrequency(x/mRECT.W());if(f>d.rate*.5)break;float val=sampleAt(spectrum,f);if(kind==2)val+=float(response(f));float xx=mRECT.L+x,yy=kind==1?sy(val):py(val);if(first){g.PathMoveTo(xx,yy);first=false;}else if(kind!=2||x%7<4)g.PathLineTo(xx,yy);else g.PathMoveTo(xx,yy);lastX=xx;}
      if(first)return;
      if(kind==3){g.PathLineTo(lastX,mRECT.B-24);g.PathLineTo(mRECT.L,mRECT.B-24);g.PathClose();g.PathFill(waterFill);
        g.PathClear();bool begin=true;for(int x=0;x<=int(mRECT.W());++x){double f=mb4::graphFrequency(x/mRECT.W());if(f>d.rate*.5)break;float yy=py(sampleAt(spectrum,f));if(begin){g.PathMoveTo(mRECT.L+x,yy);begin=false;}else g.PathLineTo(mRECT.L+x,yy);}}
      g.PathStroke(color,width);

    };
    // Layered water fill, using the measured surface as its hard upper bound.
    // Small animated highlights are decorative and remain below that surface.
    auto waterLayer=[&](){
      const int end=std::min(int(mRECT.W()),int(mRECT.W()*mb4::graphPosition(d.rate*.5)));if(end<2)return;
      const float floor=mRECT.B-24;
      auto surface=[&](int x){return py(sampleAt(d.outputSpec,mb4::graphFrequency(x/mRECT.W())));};
      auto fill=[&](float fraction,const IColor& c){g.PathClear();for(int x=0;x<=end;x+=2){const float y=surface(x)+(floor-surface(x))*fraction;if(!x)g.PathMoveTo(mRECT.L+x,y);else g.PathLineTo(mRECT.L+x,y);}g.PathLineTo(mRECT.L+end,surface(end)+(floor-surface(end))*fraction);g.PathLineTo(mRECT.L+end,floor);g.PathLineTo(mRECT.L,floor);g.PathClose();g.PathFill(c);};
      fill(0.f,IColor(86,83,185,220));fill(.35f,IColor(48,40,153,197));fill(.72f,IColor(43,19,112,167));
      // Short specular ripples move with the UI clock; exact data remains on top.
      for(int i=0;i<28;++i){const int x=int((i+.5f)*end/28);const float y=surface(x),room=floor-y;if(room<8)continue;const float length=std::min(13.f,float(end-x-2));if(length<2)continue;const float lift=std::min(room*.30f,4.f+2.f*std::sin(bubbles.phase*2.f+i*1.7f));g.PathClear();g.PathMoveTo(mRECT.L+x,y+lift);for(int j=2;j<=int(length);j+=2){float local=surface(x+j);g.PathLineTo(mRECT.L+x+j,std::min(floor,std::max(local+1.f,y+lift+std::sin(j*.45f+bubbles.phase*2.f))));}g.PathStroke(IColor(125,255,255,255),1.3f);
        // Tiny glints at sharp crests, animated above the water but inside the tub.
        const float rise=std::min(surface(std::max(0,x-8)),surface(std::min(end,x+8)))-y;
        if(rise>4.f){const float phase=.5f+.5f*std::sin(bubbles.phase*3.2f+i*2.4f);const float yy=y-std::min(12.f,rise*.5f)*phase;if(yy>mRECT.T+20)g.FillCircle(IColor(155,101,185,215),mRECT.L+x+2.f*phase,yy,1.2f+phase*.6f);}
      }
    };
    auto foamLayer=[&](){
      const float ceiling=mRECT.T+19.f, floor=mRECT.B-24.f;
      const int end=std::min(int(mRECT.W()),int(mRECT.W()*mb4::graphPosition(d.rate*.5)));if(end<=0)return;
      auto bounds=[&](float x){const double f=mb4::graphFrequency(std::clamp(x/mRECT.W(),0.f,1.f));const float water=py(sampleAt(d.outputSpec,f)),top=std::clamp(py(sampleAt(d.spec,f)),ceiling,floor);return std::array<float,2>{std::min(water,top),water};};
      // Translucent foam field throughout the gap, solid white suds at the
      // lower boundary, then packed multi-bubble sprites above it.
      g.PathClear();for(int x=0;x<=end;++x){if(x%4!=0&&x!=end)continue;const auto b=bounds(float(x));if(x==0)g.PathMoveTo(mRECT.L+x,b[0]);else g.PathLineTo(mRECT.L+x,b[0]);}
      for(int x=end;x>=0;--x){if(x%4!=0&&x!=end)continue;g.PathLineTo(mRECT.L+x,bounds(float(x))[1]);}g.PathClose();g.PathFill(IColor(95,246,254,255));
      // White foam at the base of the gap, then translucent connected bubbles.
      g.PathClear();for(int x=0;x<=end;++x){if(x%4!=0&&x!=end)continue;const auto b=bounds(float(x));const float top=b[1]-GapFoam::backbone(b[1]-b[0]);if(x==0)g.PathMoveTo(mRECT.L+x,top);else g.PathLineTo(mRECT.L+x,top);}
      for(int x=end;x>=0;--x){if(x%4!=0&&x!=end)continue;g.PathLineTo(mRECT.L+x,bounds(float(x))[1]);}g.PathClose();g.PathFill(IColor(255,255,255,255));
      for(int i=0;i<GapFoam::anchors;++i){const float x=(i+.5f)*mRECT.W()/GapFoam::anchors;if(x>end)break;const auto b=bounds(x);const float h=b[1]-b[0];
        for(int layer=0;layer<GapFoam::count(h);++layer){const auto p=GapFoam::sprite(h,i,layer,bubbles);if(p.radius<=0)continue;
          const float xx=std::clamp(x+p.dx,p.radius,end-p.radius);const auto local=bounds(xx);const float localGap=local[1]-local[0];if(localGap<3)continue;
          const float r=std::min(p.radius,localGap*.48f);const float yy=std::clamp(local[1]+p.dy,local[0]+r,local[1]-r);
          if(bubble.IsValid())g.DrawFittedBitmap(bubble,IRECT(mRECT.L+xx-r,yy-r,mRECT.L+xx+r,yy+r));else {g.DrawCircle(rim,mRECT.L+xx,yy,r,nullptr,.8f);g.FillCircle(foam,mRECT.L+xx-r*.35f,yy-r*.35f,r*.22f);}
        }
      }
    };
    if(d.valid&&d.live){
      waterLayer();
      foamLayer();
      trace(d.spec,targetColor,1.4f,2); // always dashed, including unity
      trace(d.outputSpec,outColor,2.f,4);
      trace(d.spec,ink,1.1f,0);
      if(d.mask&&d.showSide)trace(d.sideSpec,scColor,1.6f,1);
    }
    bool showFocusScale=false;for(int b=0;b<count;++b)showFocusScale|=bands[b].focus;
    // Draw the static maximum-cut curve on a separate 0..-120 dB scale.
    // Its width comes from the same filter response as the audio engine.
    for(int b=0;b<count;++b)if(bands[b].focus){const auto& q=bands[b];const double hz=center(b);const float x=px(hz),y=focusY(q.focusDepth),base=focusY(0);auto color=bandInk[b];std::array<float,PLUG_WIDTH/2+1> ys{};int points=0;for(int k=0;k<=int(mRECT.W())&&points<int(ys.size());k+=2){const double f=mb4::graphFrequency(k/mRECT.W());const float yy=focusY(-mb4::shapedFocusResponse(f,hz,q.focusQ,q.focusWidth,-q.focusDepth,d.rate,q.focusFlat));ys[points++]=yy;}g.PathClear();for(int k=0;k<points;++k){if(!k)g.PathMoveTo(mRECT.L,ys[k]);else g.PathLineTo(mRECT.L+k*2,ys[k]);}g.PathStroke(color,1.4f);
      // Mark the bandpass half-power width independently of the selected depth.
      const double u=1./q.focusQ,lo=(std::sqrt(u*u+4)-u)/2,hi=1./lo,t=std::tan(mb4::pi*hz/d.rate);const float left=px(std::atan(t*lo)*d.rate/mb4::pi),right=px(std::atan(t*hi)*d.rate/mb4::pi);line(g,color,left,base,right,base,2);line(g,color,left,base-3,left,base+3);line(g,color,right,base-3,right,base+3);
      if(q.focusWidth>0){const float fl=px(hz*std::exp2(-q.focusWidth*.5)),fr=px(hz*std::exp2(q.focusWidth*.5));const float wy=q.focusFlat?y:focusY(q.focusDepth*.8);line(g,scColor,fl,wy,fr,wy,1);line(g,scColor,fl,wy-4,fl,wy+4);line(g,scColor,fr,wy-4,fr,wy+4);}g.FillCircle(scColor,x,y,6);}

    // Ducks follow real measured output at each active focus frequency.
    // Visual inertia never changes audio timing or parameter values.
    if(!d.showDucks||!d.live||!d.valid){for(auto& r:riders)r.clear();}
    else for(int b=0;b<4;++b){auto& r=riders[b];if(b>=count||!bands[b].focus||bands[b].bypass){r.clear();continue;}
      const double hz=center(b);const float xx=px(hz),water=py(sampleAt(d.outputSpec,hz));
      r.advance(water,dt);const float left=b==0?mRECT.L:px(cross[boundaries[b-1]]),right=b==count-1?mRECT.R:px(cross[boundaries[b]]);
      // Fit sprite inside the owning band, even in a narrow band; keep the
      // real focus handle at its true frequency, with a small visual tether.
      const float h=std::min(27.f,std::max(1.f,(right-left-6.f)/(float(duckWidth)/duckHeight+.28f))),w=h*duckWidth/duckHeight;
      const float cx=duckAnchor(xx,left,right,w*.5f+h*.14f),cy=std::clamp(r.y-h*.37f,mRECT.T+20+h*.5f,mRECT.B-24-h*.5f);
      if(std::abs(cx-xx)>4.f)line(g,scColor,xx,water,cx,cy+h*.37f,.8f);
      if(duck.IsValid()){g.PathTransformSave();g.PathTransformTranslate(cx,cy);g.PathTransformRotate(r.angle);g.DrawFittedBitmap(duck,IRECT(-w*.5f,-h*.5f,w*.5f,h*.5f));g.PathTransformRestore();}
      else g.FillCircle(accent,cx,cy,5.f);
    }
    for(int b=0;b<count;++b)if(bands[b].focus)g.DrawCircle(scColor,px(center(b)),focusY(bands[b].focusDepth),6.f,nullptr,1.5f);
    for(int j=0;j<count-1;++j){int id=boundaries[j];double hz=cross[id];float x=px(hz);line(g,colors[j],x,mRECT.T+18,x,mRECT.B-24,2);g.FillCircle(colors[j],x,mRECT.T+29,6);char s[24];std::snprintf(s,sizeof(s),"%.0f Hz",hz);label(g,IRECT(x-40,mRECT.T+36,x+40,mRECT.T+53),s,12,ink);}
    // Porcelain curves cover only the bottom two corners of the plot. The
    // top is open and square. Frequency ticks are below the water floor.
    const float floor=mRECT.B-24,rad=21.f;
    // Fit the footer inside the tapered porcelain wall. The old full-width
    // rectangle covered the outer shell at its two bottom corners.
    g.PathClear();g.PathMoveTo(mRECT.L,floor);g.PathLineTo(mRECT.R,floor);g.PathLineTo(mRECT.R-12,mRECT.B);g.PathLineTo(mRECT.L+12,mRECT.B);g.PathClose();g.PathFill(tub);
    for(int side:{0,1}){const float edge=side?mRECT.R:mRECT.L,sign=side?-1.f:1.f;
      g.PathClear();g.PathMoveTo(edge,floor-rad);g.PathLineTo(edge,floor);g.PathLineTo(edge+sign*rad,floor);
      for(int i=0;i<=12;++i){const double angle=mb4::pi*.5*i/12.;g.PathLineTo(edge+sign*rad*(1.f-float(std::sin(angle))),floor-rad+rad*float(std::cos(angle)));}
      g.PathClose();g.PathFill(tub);
    }
    // Axis text is drawn last, with separate columns for focus and output.
    for(int db:{-120,-90,-60,-30,0}){char t[16];std::snprintf(t,sizeof(t),"%d dB",db);
      if(py(db)>mRECT.T+56){const float y=std::min(py(db),floor-8);label(g,IRECT(mRECT.R-64,y-13,mRECT.R-8,y+2),t,10,muted);}
      if(d.mask&&d.showSide&&sy(db)>mRECT.T+56){const float y=std::min(sy(db),floor-11);label(g,IRECT(mRECT.L+8,y-7,mRECT.L+70,y+7),t,10,scColor);}}
    if(showFocusScale){for(int depth:{0,30,60,90,120}){char t[24];std::snprintf(t,sizeof(t),"F -%d dB",depth);const float y=focusY(depth);if(y>mRECT.T+65&&y<mRECT.B-31)label(g,IRECT(mRECT.R-135,y-8,mRECT.R-70,y+6),t,10,scColor);}}
    for(int hz:{20,50,100,200,500,1000,2000,5000,10000,20000}){float x=px(hz);char s[16];if(hz>=1000)std::snprintf(s,sizeof(s),"%dk",hz/1000);else std::snprintf(s,sizeof(s),"%d",hz);float cx=std::clamp(x,mRECT.L+21,mRECT.R-21);label(g,IRECT(cx-21,mRECT.B-22,cx+21,mRECT.B),s,11,muted);}
  }
};
class Meter final:public IControl {
  Display& d;int slot,count;IColor c;bool gr;
public:
  Meter(const IRECT& r,Display& v,int index,int n,const IColor& color,bool reduction=false):IControl(r),d(v),slot(index),count(n),c(color),gr(reduction){SetIgnoreMouse(true);}
  bool IsDirty() override {return true;}
  void Draw(IGraphics& g) override {
    float maxv=0;for(int j=0;j<count;++j){float v=d.meters[slot+j];maxv=std::max(maxv,v);float db=gr?v:float(mb4::db(v));float f=gr?reductionPosition(db):std::clamp((db+60)/60.f,0.f,1.f);float y=mRECT.T+j*9;g.FillRect(grid,IRECT(mRECT.L,y,mRECT.R,y+6));g.FillRect(!gr&&db>=0?colors[3]:c,IRECT(mRECT.L,y,mRECT.L+mRECT.W()*f,y+6));}
    char s[32];if(!gr&&maxv<.00001f)std::snprintf(s,sizeof(s),"-inf dBFS");else std::snprintf(s,sizeof(s),gr?"%.1f dB GR":"%+.1f dBFS",gr?-maxv:mb4::db(maxv));plaque(g,IRECT(mRECT.L,mRECT.T+count*9,mRECT.R,mRECT.B),s,12,muted);
  }
};
// Native popup uses the same automatable parameter IDs as R003.
class SpectralToggle final:public IControl {
  MB4Dynamics& p;Display& d;int band;
public:
  SpectralToggle(const IRECT& r,MB4Dynamics& plug,Display& display,int b):IControl(r),p(plug),d(display),band(b){}
  bool IsDirty()override{return true;}
  void OnMouseDown(float,float,const IMouseMod& m)override{if(!m.L)return;const int source=int(p.GetParam(idx(band,Detector))->Value());if(source==mb4::InternalFull)return;const int id=source==mb4::InternalBand?wideIdx(band):spectralIdx(band);if(writeParam(p,id,!p.GetParam(id)->Value())){if(source==mb4::InternalBand)d.internalRouteChoice[band]=p.GetParam(id)->Value()!=0.?1:0;else d.externalRouteChoice[band]=p.GetParam(id)->Value()!=0.?1:0;if(p.autoApplyLearn)d.requestRelearn(p,"Detector selected - waiting for audio");}SetDirty(false);}
  void Draw(IGraphics& g)override{const bool ext=p.GetParam(idx(band,Detector))->Value()>=mb4::ExternalBand;const bool on=p.GetParam(spectralIdx(band))->Value()!=0,wide=p.GetParam(wideIdx(band))->Value()!=0;const bool internalBand=p.GetParam(idx(band,Detector))->Value()==mb4::InternalBand;g.FillRoundRect((ext&&on)||(internalBand&&wide)?accent:grid,mRECT,3);label(g,mRECT,!ext?(internalBand?(wide?"Band comp":"Peak comp"):"Full band"):on?"Spectral SC":"Full band",11,ext||internalBand?ink:muted);}
};
class DetectorSelect final:public IControl {
  MB4Dynamics& p;Display& d;int band;
public:
  DetectorSelect(const IRECT& r,MB4Dynamics& plug,Display& display,int b):IControl(r),p(plug),d(display),band(b){}
  void OnMouseDown(float x,float,const IMouseMod& m) override {if(!m.L)return;const int current=std::clamp(int(p.GetParam(idx(band,Detector))->Value()),0,3);int next=current;if(x>=mRECT.L&&x<mRECT.L+24)next=(current+3)%4;else if(x<=mRECT.R&&x>mRECT.R-24)next=(current+1)%4;
    if(next==current||!writeParam(p,idx(band,Detector),next))return;
    // A manually placed internal EQ cut becomes a triggered duck when the
    // user explicitly switches to a sidechain detector, and vice versa.
    if((current>=mb4::ExternalBand)!=(next>=mb4::ExternalBand)&&p.GetParam(focusIdx(band,FocusEnable))->Value()!=0.&&(p.GetParam(manualFocusIdx(band))->Value()!=0.||p.GetParam(fixedFocusIdx(band))->Value()!=0.)){
      writeParam(p,fixedFocusIdx(band),next<mb4::ExternalBand);writeParam(p,manualFocusIdx(band),next>=mb4::ExternalBand);
    }}
  bool IsDirty() override{return true;}
  void Draw(IGraphics& g) override {const int source=std::clamp(int(p.GetParam(idx(band,Detector))->Value()),0,3);const bool ext=source>=2;const char* names[]={p.GetParam(wideIdx(band))->Value()!=0.?"Internal band":"Internal peaks","Internal full range","External band","External full range"};
    porcelainTiles(g,mRECT);label(g,mRECT,names[source],13,ext?scColor:ink);label(g,IRECT(mRECT.L+2,mRECT.T,mRECT.L+23,mRECT.B),"<",15,ink);label(g,IRECT(mRECT.R-23,mRECT.T,mRECT.R-2,mRECT.B),">",15,ink);
  }
};
class SideStatus final:public IControl {
  Display& d;
public:
  SideStatus(const IRECT& r,Display& v):IControl(r),d(v){SetIgnoreMouse(true);}
  bool IsDirty() override{return true;}
  void Draw(IGraphics& g) override {const char* status=!d.live?"Audio stopped":d.duplicate?"Aux mirrors main - ignored":!d.mask?"Aux bus inactive":d.sideSignal()?"Sidechain signal present":"Aux active / silent";
    plaque(g,mRECT,status,12,d.sideSignal()?scColor:muted);}
};
class LearnStatus final:public IControl {
  Display& d;MB4Dynamics& p;
public: LearnStatus(const IRECT& r,Display& state,MB4Dynamics& plug):IControl(r),d(state),p(plug){}bool IsDirty()override{return true;}
  void OnMouseDown(float,float,const IMouseMod& m)override{if(m.L&&p.effectAudit.load())p.effectAudit.store(0);}
  void Draw(IGraphics& g)override{const int a=std::clamp(p.effectAudit.load(),0,6);if(a){const char* names[]={"","Glue","Recovery","Saturation","Lift","Matched processed","Matched clean"};char text[100];std::snprintf(text,sizeof(text),a>=5?"A/B %s | raw level difference %.1f dB | click to exit":"AUDITION %s delta %.1f dB | click to exit",names[a],p.effectAuditMilliDb.load()/1000.);plaque(g,mRECT,text,12,scColor);}else plaque(g,mRECT,d.learnStatus.c_str(),12,d.hasGuess?scColor:muted);}
};
// Preset operations run only from explicit editor actions. No audio-thread I/O.
inline std::filesystem::path presetDirectory(){
#ifdef MB4_WINDOW_SCALE_TEST
  return WindowScalePreference::path().parent_path()/"presets";
#else
  auto p=mb4::AutoLearnPreference::path();return p.empty()?p:p.parent_path()/"Presets";
#endif
}
using UserPreset=presets::State<NumParams>;
inline UserPreset capturePreset(MB4Dynamics& p,Display& d,float scale){
  UserPreset s;s.values=Display::params(p);s.prefs={int(p.strength),int(p.autoApplyLearn),int(d.showSide),int(d.showDucks),int(p.acceptMirroredAux.load()),std::clamp(int(std::lround(scale*100)),50,125)};return s;
}
inline bool applyPreset(MB4Dynamics& p,Display& d,const UserPreset& s,IGraphics& g){
  if(!presets::valid(s.prefs))return false;
  for(int i=0;i<NumParams;++i){auto* par=p.GetParam(i);double v=s.values[i];if(!std::isfinite(v)||v<par->GetMin()-1e-7||v>par->GetMax()+1e-7||std::abs(par->Constrain(v)-v)>1e-5)return false;}
  auto old=Display::params(p);d.cancel(p);bool ok=true;
  for(int i=0;i<NumParams;++i)if(std::abs(old[i]-s.values[i])>1e-8){if(!writeParam(p,i,s.values[i])||std::abs(p.GetParam(i)->Value()-s.values[i])>1e-5){ok=false;break;}}
  bool rollback=true;if(!ok)for(int i=0;i<NumParams;++i)if(std::abs(p.GetParam(i)->Value()-old[i])>1e-8)rollback=writeParam(p,i,old[i])&&rollback;
  if(ok){p.strength=mb4::Strength(s.prefs.strength);p.autoApplyLearn=s.prefs.autoApply!=0;d.showSide=s.prefs.showSide!=0;d.showDucks=s.prefs.showDucks!=0;p.acceptMirroredAux.store(s.prefs.mirroredAux!=0);}
  p.audition.store(-1);p.effectAudit.store(0);p.restoredState.fetch_add(1,std::memory_order_release);d.observeRestore(p);if(ok)for(int b=0;b<4;++b){d.internalRouteChoice[b]=s.values[wideIdx(b)]==0.?1:0;d.externalRouteChoice[b]=s.values[spectralIdx(b)]!=0.?1:0;}p.SendCurrentParamValuesFromDelegate();d.syncCount(p);d.syncStrength(p);
  if(ok&&std::abs(g.GetDrawScale()-s.prefs.scale*.01f)>.001f)g.Resize(PLUG_WIDTH,PLUG_HEIGHT,s.prefs.scale*.01f,true);
  d.learnStatus=ok?"Preset loaded - select intensity/style to relearn":rollback?"Preset rejected by host - previous values restored":"Preset rejected - check host parameters";return ok;
}
// Dedicated scrollable overlay: do not change the other platform menus.
class PresetList final:public IControl {
  MB4Dynamics& p;Display& d;std::vector<std::filesystem::path> files;size_t first=0;
  static constexpr float left=751,right=1004,top=110,row=22,itemsTop=top+row,footer=itemsTop+presets::pageSize*row,bottom=footer+row;
  size_t maxFirst()const{return files.size()>presets::pageSize?files.size()-presets::pageSize:0;}
  void scroll(int amount){if(amount<0)first-=std::min(first,size_t(-amount));else first=std::min(maxFirst(),first+size_t(amount));SetDirty(false);}
  void loadFile(const std::filesystem::path& file){Hide(true);UserPreset s;if(!presets::load(file,s)){d.learnStatus="Invalid or incompatible preset";return;}if(applyPreset(p,d,s,*GetUI())){d.presetName=file.stem().u8string();presets::remember(presetDirectory(),file);}else d.learnStatus="Preset could not be applied";}
public:
  PresetList(MB4Dynamics& plug,Display& display):IControl(IRECT(left,top,right,bottom)),p(plug),d(display){SetTargetRECT(IRECT(0,0,PLUG_WIDTH,PLUG_HEIGHT));}
  void open(){files=presets::catalog(presetDirectory());first=0;Hide(false);SetDirty(false);}
  // Only the popup is dirty, not the full-editor dismissal hit area.
  void OnResize()override{SetTargetRECT(IRECT(0,0,PLUG_WIDTH,PLUG_HEIGHT));SetDirty(false);}
  void Draw(IGraphics& g)override{
    g.FillRect(panel,IRECT(left,top,right,bottom));g.FillRect(grid,IRECT(left,top,right,itemsTop));
    label(g,IRECT(left,top,left+42,itemsTop),"Up",12,first?ink:muted);
    label(g,IRECT(right-48,top,right,itemsTop),"Down",12,first<maxFirst()?ink:muted);
    std::string count=files.empty()?"No presets":std::to_string(first+1)+"-"+std::to_string(std::min(files.size(),first+presets::pageSize))+" / "+std::to_string(files.size());label(g,IRECT(left+42,top,right-48,itemsTop),count.c_str(),12,ink);
    for(size_t n=0;n<presets::pageSize&&first+n<files.size();++n){auto name=files[first+n].stem().u8string();IRECT r(left,itemsTop+n*row,right,itemsTop+(n+1)*row);g.FillRect(name==d.presetName?accent:(n%2?panel:IColor(255,239,241,228)),r);label(g,r,name.c_str(),12,ink);}
    g.FillRect(grid,IRECT(left,footer,right,bottom));label(g,IRECT(left,footer,right,bottom),"Open preset file...",12,ink);
  }
  void OnMouseWheel(float,float,const IMouseMod&,float delta)override{if(delta<0)scroll(1);else if(delta>0)scroll(-1);}
  void OnMouseDown(float x,float y,const IMouseMod& m)override{if(!m.L)return;
    if(x<left||x>right||y<top||y>=bottom){Hide(true);return;}
    if(y<itemsTop){if(x<left+42)scroll(-10);else if(x>right-48)scroll(10);return;}
    if(y>=footer){Hide(true);auto root=presetDirectory();WDL_String name,path;path.Set(root.u8string().c_str());GetUI()->PromptForFile(name,path,EFileAction::Open,"rdpreset");if(name.GetLength())loadFile(std::filesystem::u8path(name.Get()));return;}
    const size_t n=first+size_t((y-itemsTop)/row);if(n<files.size())loadFile(files[n]);
  }
};
class PresetSelect final:public IControl {
  Display& d;PresetList* list;
public:
  PresetSelect(const IRECT& r,Display& display,PresetList* popup):IControl(r),d(display),list(popup){}
  bool IsDirty()override{return true;}
  void Draw(IGraphics& g)override{std::string t=d.presetName.empty()?"Presets v":d.presetName+" v";plaque(g,mRECT,t.c_str(),12,ink);}
  void OnMouseDown(float,float,const IMouseMod& m)override{if(m.L)list->open();}
};
class PresetSave final:public IControl {
  MB4Dynamics& p;Display& d;
public:
  PresetSave(const IRECT& r,MB4Dynamics& plug,Display& display):IControl(r),p(plug),d(display){}
  void Draw(IGraphics& g)override{plaque(g,mRECT,"Save Preset",12,ink);}
  void OnMouseDown(float,float,const IMouseMod& m)override{if(!m.L)return;auto root=presetDirectory();if(!presets::ensureDirectory(root)){d.learnStatus="Cannot create preset directory";return;}WDL_String name,path;path.Set(root.u8string().c_str());GetUI()->PromptForFile(name,path,EFileAction::Save,"rdpreset");if(!name.GetLength())return;auto file=presets::withExtension(std::filesystem::u8path(name.Get()));if(!presets::save(file,capturePreset(p,d,GetUI()->GetDrawScale()))){d.learnStatus="Preset save failed";return;}d.presetName=file.stem().u8string();d.learnStatus=presets::remember(root,file)?"Preset saved":"Preset saved - open file to load";}
};
class SettingsMenu final:public IControl {
  MB4Dynamics& p;Display& d;
  static constexpr std::array<float,7> scales{.5f,.65f,.75f,.85f,1.f,1.15f,1.25f};
public:
  SettingsMenu(const IRECT& r,MB4Dynamics& plug,Display& display):IControl(r),p(plug),d(display){}
  void OnMouseDown(float,float,const IMouseMod& m) override {if(!m.L)return;auto& menu=GetUI()->GetPromptMenu();menu.Clear();menu.SetRootTitle("Rubber Duck Settings");
    auto* sizeMenu=new IPopupMenu();const char* labels[]={"50%","65%","75%","85%","100%","115%","125%"};
    for(int i=0;i<7;++i)sizeMenu->AddItem(new IPopupMenu::Item(labels[i],std::abs(GetUI()->GetDrawScale()-scales[i])<.005f?IPopupMenu::Item::kChecked:0,100+i),-1);menu.AddItem(new IPopupMenu::Item("Window Size",sizeMenu),-1);
    auto* bandMenu=new IPopupMenu();for(int n=1;n<=4;++n){char t[24];std::snprintf(t,sizeof(t),"%d band%s",n,n==1?"":"s");bandMenu->AddItem(new IPopupMenu::Item(t,countOf(p)==n?IPopupMenu::Item::kChecked:0,200+n),-1);}menu.AddItem(new IPopupMenu::Item("Number of Bands",bandMenu),-1);
    auto* linkMenu=new IPopupMenu();for(int k=0;k<=4;++k){char t[32];if(k==0)std::snprintf(t,sizeof(t),"Off (independent)");else std::snprintf(t,sizeof(t),"%d%% linked",k*25);linkMenu->AddItem(new IPopupMenu::Item(t,std::abs(p.GetParam(GlueLink)->Value()-k*25.)<.5?IPopupMenu::Item::kChecked:0,1250+k),-1);}menu.AddItem(new IPopupMenu::Item("Multiband glue link",linkMenu),-1);
    auto* detMenu=new IPopupMenu();auto* hpMenu=new IPopupMenu();auto* lpMenu=new IPopupMenu();
    constexpr std::array<int,9> hp{0,30,40,60,80,120,150,250,500};constexpr std::array<int,7> lp{0,500,1000,2000,4000,8000,12000};
    auto addFilter=[&](IPopupMenu* m,int param,int tag,const auto& choices){for(int k=0;k<int(choices.size());++k){char t[32];if(!choices[k])std::snprintf(t,sizeof(t),"Off");else std::snprintf(t,sizeof(t),"%d Hz",choices[k]);m->AddItem(new IPopupMenu::Item(t,std::abs(p.GetParam(param)->Value()-choices[k])<.5?IPopupMenu::Item::kChecked:0,tag+k),-1);}};
    addFilter(hpMenu,DetectorHP,1300,hp);addFilter(lpMenu,DetectorLP,1320,lp);
    detMenu->AddItem(new IPopupMenu::Item("High-pass",hpMenu),-1);detMenu->AddItem(new IPopupMenu::Item("Low-pass",lpMenu),-1);
    detMenu->AddItem(new IPopupMenu::Item("Spectral and focus detectors unchanged",IPopupMenu::Item::kDisabled),-1);menu.AddItem(new IPopupMenu::Item("Conventional detector EQ",detMenu),-1);
    auto* peakMenu=new IPopupMenu();const bool tp=p.GetParam(PeakAlgorithm)->Value()>=.5;const char* peakNames[]={"Off",tp?"-3 dBTP":"-3 dBFS",tp?"-1 dBTP":"-1 dBFS",tp?"-0.3 dBTP":"-0.3 dBFS"};for(int k=0;k<4;++k)peakMenu->AddItem(new IPopupMenu::Item(peakNames[k],int(p.GetParam(PeakProtection)->Value())==k?IPopupMenu::Item::kChecked:0,1360+k),-1);menu.AddItem(new IPopupMenu::Item("Output peak protection",peakMenu),-1);
    auto* limiterMenu=new IPopupMenu();limiterMenu->AddItem(new IPopupMenu::Item("Sample peak (zero latency)",!tp?IPopupMenu::Item::kChecked:0,1380),-1);limiterMenu->AddItem(new IPopupMenu::Item("True peak (5 ms lookahead)",tp?IPopupMenu::Item::kChecked:0,1381),-1);menu.AddItem(new IPopupMenu::Item("Output limiter type",limiterMenu),-1);
    auto* abMenu=new IPopupMenu();const char* abNames[]={"Normal output","A - matched clean","B - matched processed"};const int abModes[]={0,6,5};for(int k=0;k<3;++k)abMenu->AddItem(new IPopupMenu::Item(abNames[k],p.effectAudit.load()==abModes[k]?IPopupMenu::Item::kChecked:0,1370+k),-1);abMenu->AddItem(new IPopupMenu::Item("RMS matched; attenuates louder path",IPopupMenu::Item::kDisabled),-1);menu.AddItem(new IPopupMenu::Item("Level-matched A/B",abMenu),-1);
    auto* osMenu=new IPopupMenu();const char* osNames[]={"Off (1x)","2x","4x"};for(int k=0;k<3;++k)osMenu->AddItem(new IPopupMenu::Item(osNames[k],int(p.GetParam(SaturationOS)->Value())==k?IPopupMenu::Item::kChecked:0,1350+k),-1);menu.AddItem(new IPopupMenu::Item("Saturation oversampling",osMenu),-1);
    auto* colorMenu=new IPopupMenu();for(int k=0;k<mb4::SaturationCharacterCount;++k)colorMenu->AddItem(new IPopupMenu::Item(mb4::saturationCharacterNames[k],int(p.GetParam(SaturationStyle)->Value())==k?IPopupMenu::Item::kChecked:0,1340+k),-1);menu.AddItem(new IPopupMenu::Item("Saturation character",colorMenu),-1);
    if(d.duplicate||p.acceptMirroredAux.load())menu.AddItem(new IPopupMenu::Item("Accept identical auxiliary audio",p.acceptMirroredAux.load()?IPopupMenu::Item::kChecked:0,306),-1);
    menu.AddItem(new IPopupMenu::Item("Animated ducks",d.showDucks?IPopupMenu::Item::kChecked:0,307),-1);
    menu.AddItem(new IPopupMenu::Item(d.showSide?"Hide sidechain spectrum":"Show sidechain spectrum",0,301),-1);
    menu.AddItem(new IPopupMenu::Item("Sidechain track: choose in DAW routing",IPopupMenu::Item::kDisabled),-1);
    auto* auditMenu=new IPopupMenu();const char* auditNames[]={"Normal output","Listen to glue difference","Listen to recovery difference","Listen to saturation difference","Listen to detail difference"};
    for(int k=0;k<5;++k)auditMenu->AddItem(new IPopupMenu::Item(auditNames[k],p.effectAudit.load()==k?IPopupMenu::Item::kChecked:0,1030+k),-1);
    char deltaText[80];std::snprintf(deltaText,sizeof(deltaText),"Difference / output RMS: %.1f dB",p.effectAuditMilliDb.load()/1000.);auditMenu->AddItem(new IPopupMenu::Item(deltaText,IPopupMenu::Item::kDisabled),-1);
    auditMenu->AddItem(new IPopupMenu::Item("Allow a second to settle; close to exit",IPopupMenu::Item::kDisabled),-1);menu.AddItem(new IPopupMenu::Item("Effect difference audition",auditMenu),-1);
    menu.AddItem(new IPopupMenu::Item("Auto Apply learned settings",p.autoApplyLearn?IPopupMenu::Item::kChecked:0,302),-1);
    menu.AddItem(new IPopupMenu::Item("Learn / relearn compression",0,303),-1);
    menu.AddItem(new IPopupMenu::Item("Apply recommendation",d.hasGuess&&!d.review&&!d.reviewPending?0:IPopupMenu::Item::kDisabled,304),-1);
    menu.AddItem(new IPopupMenu::Item("Cancel learning",d.token||d.review||d.reviewPending?0:IPopupMenu::Item::kDisabled,305),-1);
    if(d.hasGuess){auto* details=new IPopupMenu();if(d.outputChecked){char t[128];std::snprintf(t,sizeof(t),"Output check: RMS %+.1f dB / peak %.1f dBFS%s",d.reviewedRms,d.reviewedPeak,d.outputSafe?"":" - caution");details->AddItem(new IPopupMenu::Item(t,IPopupMenu::Item::kDisabled),-1);}else details->AddItem(new IPopupMenu::Item("Output check: not evaluated",IPopupMenu::Item::kDisabled),-1);for(int i:mb4::boundaryIndices(d.learnedCount))if(i>=0){char t[64];std::snprintf(t,sizeof(t),"Crossover %d: %.0f Hz",i+1,d.proposed[i]);details->AddItem(new IPopupMenu::Item(t,IPopupMenu::Item::kDisabled),-1);}for(int b=0;b<d.learnedCount;++b){auto& q=d.guess.bands[b];if(!q.selected)continue;char t[128];std::snprintf(t,sizeof(t),"B%d: %.1f dB / %.1f:1 / %.1f ms / %.0f ms / range %.1f dB / knee %.0f dB / mix %.0f%%",b+1,q.threshold,q.ratio,q.attack,q.release,q.range,q.knee,q.mix*100.);details->AddItem(new IPopupMenu::Item(t,IPopupMenu::Item::kDisabled),-1);if(d.internal){std::snprintf(t,sizeof(t),"B%d Profile: %s / active %.0f%% / strong %.0f%%",b+1,mb4::signalKindName(q.character.kind),q.character.duty*100.,q.character.strongDuty*100.);details->AddItem(new IPopupMenu::Item(t,IPopupMenu::Item::kDisabled),-1);}if(d.internal&&q.detectorCalibrated){std::snprintf(t,sizeof(t),"B%d Detector %.1f dB / %s / adjustment %+.1f dB",b+1,q.detectorPeak,q.wide?"Band comp":"Peak comp",q.detectorCorrection);details->AddItem(new IPopupMenu::Item(t,IPopupMenu::Item::kDisabled),-1);}if(q.focus.hz>0){std::snprintf(t,sizeof(t),"B%d Focus: %.0f Hz / Q %.2f / -%.1f dB",b+1,q.focus.hz,q.focus.q,q.focus.depth);details->AddItem(new IPopupMenu::Item(t,IPopupMenu::Item::kDisabled),-1);}}menu.AddItem(new IPopupMenu::Item("Recommendation details",details),-1);}
    GetUI()->CreatePopupMenu(*this,menu,mRECT);
  }
  void OnPopupMenuSelection(IPopupMenu* menu,int) override {if(!menu)return;auto* item=menu->GetChosenItem();if(!item)return;int i=item->GetTag();if(i>=100&&i<107){const float scale=scales[i-100];const bool saved=WindowScalePreference::set(int(std::lround(scale*100)));GetUI()->Resize(PLUG_WIDTH,PLUG_HEIGHT,scale,true);if(!saved)d.learnStatus="Window size changed - preference save failed";}else if(i>=201&&i<=204){if(countOf(p)!=i-200){if(!writeParam(p,BandCount,i-200)){d.learnStatus="Band count rejected by host";return;}d.syncCount(p);if(p.autoApplyLearn)d.requestRelearn(p,"Band count selected - waiting for audio");else{d.cancel(p);d.learnStatus="Band count changed - relearn";}}}else if(i>=1300&&i<=1308){constexpr std::array<int,9> hz{0,30,40,60,80,120,150,250,500};if(writeParam(p,DetectorHP,hz[i-1300]))d.learnStatus="Detector high-pass changed";else d.learnStatus="Detector EQ rejected by host";}else if(i>=1320&&i<=1326){constexpr std::array<int,7> hz{0,500,1000,2000,4000,8000,12000};if(writeParam(p,DetectorLP,hz[i-1320]))d.learnStatus="Detector low-pass changed";else d.learnStatus="Detector EQ rejected by host";}else if(i>=1380&&i<=1381){if(d.token||d.review||d.reviewPending)d.cancel(p);d.hasGuess=false;d.appliedGuess=false;if(writeParam(p,PeakAlgorithm,i-1380))d.learnStatus="Limiter type changed - restart playback if timing changes";}else if(i>=1360&&i<=1363){writeParam(p,PeakProtection,i-1360);}else if(i>=1370&&i<=1372){p.audition.store(-1);if(!p.selectEffectAudit(i==1371?6:i==1372?5:0))d.learnStatus="Audition allocation failed";}else if(i>=1350&&i<=1352){if(writeParam(p,SaturationOS,i-1350))d.learnStatus="Saturation oversampling changed";else d.learnStatus="Oversampling rejected by host";}else if(i>=1340&&i<1340+mb4::SaturationCharacterCount){if(writeParam(p,SaturationStyle,i-1340))d.learnStatus="Saturation character changed";else d.learnStatus="Saturation character rejected by host";}else if(i>=1250&&i<=1254){if(writeParam(p,GlueLink,(i-1250)*25.))d.learnStatus="Glue link changed";else d.learnStatus="Glue link rejected by host";}else if(i>=1030&&i<=1034){p.audition.store(-1);const bool ready=p.selectEffectAudit(i-1030);d.learnStatus=!ready?"Audition allocation failed":i==1030?"Normal output":"Effect difference audition active";}else if(i==301)d.showSide=!d.showSide;else if(i==302){const bool saved=p.setAutoApplyLearn(!p.autoApplyLearn);if(p.autoApplyLearn){p.sourceWatch=mb4::SourceWatch{};d.rearm(p);}d.syncStrength(p);if(p.autoApplyLearn&&!d.token&&!d.review&&!d.reviewPending){if(d.live&&std::max(d.meters[0],d.meters[1])>mb4::amp(-75))d.start(p);else {p.learnAttempted=false;d.learnStatus="Auto Apply on - waiting for audio";}}else if(!p.autoApplyLearn&&(d.token||d.review||d.reviewPending))d.cancel(p);if(!saved)d.learnStatus="Auto Apply changed - preference save failed";}else if(i==303)d.start(p);else if(i==304)d.apply(p);else if(i==305)d.cancel(p);else if(i==306)p.acceptMirroredAux.store(!p.acceptMirroredAux.load());else if(i==307){d.showDucks=!d.showDucks;if(!DuckPreference::save(d.showDucks,d.duckPrefPath))d.learnStatus="Duck preference save failed";}SetDirty(false);}
  void Draw(IGraphics& g) override {g.FillRect(grid,mRECT);label(g,mRECT,"Settings v",13);}

};
class StrengthControl final:public IControl {
  MB4Dynamics& p;Display& d;
public:StrengthControl(const IRECT& r,MB4Dynamics& plug,Display& state):IControl(r),p(plug),d(state){}
  bool IsDirty()override{return true;}
  void OnMouseDown(float x,float,const IMouseMod& m)override{if(!m.L||!p.autoApplyLearn)return;int n=std::clamp(int((x-mRECT.L)/mRECT.W()*mb4::strengthCount),0,mb4::strengthCount-1);auto v=mb4::Strength(n);for(auto& route:d.externalRouteChoice)if(route<0)route=1;bool saved=p.setStrength(v);d.requestRelearn(p,"Intensity selected - waiting for audio",true);if(!saved)d.learnStatus="Strength changed - preference save failed";SetDirty(false);}
  void Draw(IGraphics& g)override{const char* names[]={"Weak","Light","Moderate","Aggressive","Heavy"};for(int n=0;n<mb4::strengthCount;++n){float x=mRECT.L+mRECT.W()*n/mb4::strengthCount;IRECT r(x,mRECT.T,x+mRECT.W()/mb4::strengthCount-1,mRECT.B);bool sel=int(p.strength)==n;g.FillRect(sel?accent:grid,r);label(g,r,names[n],12,ink);}}
};
class InstrumentSelect final:public IControl {
  MB4Dynamics& p;Display& d;bool side;
public:InstrumentSelect(const IRECT& r,MB4Dynamics& plug,Display& state,bool auxiliary):IControl(r),p(plug),d(state),side(auxiliary){}
  bool IsDirty()override{return true;}
  void Draw(IGraphics& g)override{const auto role=mb4::instrument(int(std::lround(p.GetParam(side?SideInstrument:MainInstrument)->Value())));std::string title=side?"Trigger: ":"Track: ";title+=mb4::instrumentName(role);title+=" v";plaque(g,mRECT,title.c_str(),11,side?scColor:ink);}
  void OnMouseDown(float,float,const IMouseMod& m)override{if(!m.L)return;auto& menu=GetUI()->GetPromptMenu();menu.Clear();const int selected=int(std::lround(p.GetParam(side?SideInstrument:MainInstrument)->Value()));for(int i=0;i<mb4::instrumentCount;++i)menu.AddItem(new IPopupMenu::Item(mb4::instrumentNames[i],selected==i?IPopupMenu::Item::kChecked:0,1200+i),-1);GetUI()->CreatePopupMenu(*this,menu,mRECT);}
  void OnPopupMenuSelection(IPopupMenu* menu,int)override{if(!menu||!menu->GetChosenItem())return;const int role=menu->GetChosenItem()->GetTag()-1200;const int id=side?SideInstrument:MainInstrument;if(role<0||role>=mb4::instrumentCount||int(std::lround(p.GetParam(id)->Value()))==role)return;d.observeSettings(p);if(!writeParam(p,id,role)){d.learnStatus="Instrument hint rejected by host";return;}d.cancel(p);d.hasGuess=false;d.appliedGuess=false;if(p.autoApplyLearn&&!d.settingsProtected){p.learnAttempted=false;if(d.live&&std::max(d.meters[0],d.meters[1])>mb4::amp(-75))d.start(p,false);else d.learnStatus="Instrument hint selected - waiting for audio";}else d.learnStatus="Instrument hint saved - Learn / relearn to apply";SetDirty(false);}
};
class CompressionStyleSelect final:public IControl {
  MB4Dynamics& p;Display& d;
public:CompressionStyleSelect(const IRECT& r,MB4Dynamics& plug,Display& state):IControl(r),p(plug),d(state){}
  bool IsDirty()override{return true;}
  void Draw(IGraphics& g)override{std::string title="Style: ";title+=mb4::compressionStyleNames[int(mb4::compressionFlavor(int(p.GetParam(CompressionStyle)->Value())))];title+=" v";plaque(g,mRECT,title.c_str(),11,ink);}
  void OnMouseDown(float,float,const IMouseMod& m)override{if(!m.L)return;auto& menu=GetUI()->GetPromptMenu();menu.Clear();for(int i:mb4::compressionStyleMenuOrder){const auto f=mb4::compressionFlavor(i);const int n=mb4::preferredStyleBands(f);std::string t=mb4::compressionStyleNames[i];if(n)t+=" ("+std::to_string(n)+(n==1?" band)":" bands)");menu.AddItem(new IPopupMenu::Item(t.c_str(),int(p.GetParam(CompressionStyle)->Value())==i?IPopupMenu::Item::kChecked:0,1400+i),-1);}GetUI()->CreatePopupMenu(*this,menu,mRECT);}
  void OnPopupMenuSelection(IPopupMenu* menu,int)override{if(!menu||!menu->GetChosenItem())return;const int n=menu->GetChosenItem()->GetTag()-1400;if(n<0||n>=mb4::compressionStyleCount )return;if(!writeParam(p,CompressionStyle,n))return;if(p.autoApplyLearn){d.internalRouteChoice.fill(-1);d.externalRouteChoice.fill(1);}d.cancel(p);d.hasGuess=false;d.appliedGuess=false;const int preferred=mb4::preferredStyleBands(mb4::compressionFlavor(n));bool keep=false;for(int b=0;b<countOf(p);++b)keep|=p.GetParam(focusIdx(b,FocusEnable))->Value()!=0.&&(p.GetParam(manualFocusIdx(b))->Value()!=0.||p.GetParam(fixedFocusIdx(b))->Value()!=0.);if(p.autoApplyLearn){
      // A sidechain conflict is frequency-specific. A named internal style's
      // preferred layout must not remove active external bands or their cuts.
      bool externalLayout=p.externalSeen||d.sideSignal();
      for(int b=0;b<countOf(p);++b)externalLayout|=p.GetParam(idx(b,Detector))->Value()>=mb4::ExternalBand;
      if(preferred&&!keep&&!externalLayout){if(!writeParam(p,BandCount,preferred)){d.learnStatus="Style saved - band count rejected by host";SetDirty(false);return;}d.syncCount(p);}d.requestRelearn(p,"Style selected - waiting for audio",true);}else{
      const auto f=mb4::compressionFlavor(n);const auto ref=mb4::manualStyleReference(f);bool ok=true;
      auto put=[&](int id,double v){if(!writeParam(p,id,v))ok=false;};
      put(AppliedDynamics,mb4::styleResponse(f));put(AppliedSideDynamics,mb4::sideStyleResponse(f));put(SaturationStyle,mb4::styleColor(f,int(p.GetParam(SaturationStyle)->Value())));
      if(mb4::limitingStyle(f)){if(p.GetParam(PeakProtection)->Value()==0.)put(PeakProtection,2);put(PeakAlgorithm,f==mb4::CompressionFlavor::TrueLimiting?1:0);}
      put(GlueLink,0.);
      for(int b=0;b<countOf(p);++b){const bool external=p.GetParam(idx(b,Detector))->Value()>=mb4::ExternalBand;
        put(idx(b,Threshold),ref.threshold);put(idx(b,Ratio),ref.ratio);put(idx(b,Attack),ref.attack);put(idx(b,Release),ref.release);put(idx(b,Knee),ref.knee);put(idx(b,Range),ref.range);put(idx(b,Mix),100.*ref.mix);put(idx(b,Mode),!external&&ref.rms?1.:0.);put(idx(b,Bypass),0.);put(idx(b,Solo),0.);
        if(!external){put(idx(b,Detector),mb4::InternalBand);put(wideIdx(b),!ref.spectral);}
        put(glueIdx(b),0.);put(autoMakeupIdx(b),0.);put(warmthIdx(b),100.*ref.warmth);put(detailIdx(b),100.*ref.detail);
        if(p.GetParam(manualFocusIdx(b))->Value()==0.&&p.GetParam(fixedFocusIdx(b))->Value()==0.)put(focusIdx(b,FocusEnable),0.);
      }
      d.internalRouteChoice.fill(-1);d.externalRouteChoice.fill(-1);p.SendCurrentParamValuesFromDelegate();d.rearm(p);p.learnAttempted=true;d.settingsProtected=true;d.learnStatus=ok?"Model reference loaded - adjust threshold to taste":"Model reference - check host values";
    }SetDirty(false);}
};
// Each button is a UI-only momentary routing choice, not a saved parameter.
class FocusToggle final:public IControl {
  MB4Dynamics& p;Display& d;int band;
public:FocusToggle(const IRECT& r,MB4Dynamics& plug,Display& display,int b):IControl(r),p(plug),d(display),band(b){}
  bool IsDirty()override{return true;}
  void OnMouseDown(float,float,const IMouseMod& m)override{if(m.L){if(!bandOf(p,band).focus)selectManualFocus(p,band);writeParam(p,focusIdx(band,FocusEnable),!bandOf(p,band).focus);SetDirty(false);}}
  void Draw(IGraphics& g)override{bool on=bandOf(p,band).focus;g.FillRect(on?scColor:grid,mRECT);char t[48];if(on)std::snprintf(t,sizeof(t),"%s -%.1f dB",bandOf(p,band).fixedFocus?"Fixed":bandOf(p,band).manualFocus?"Dynamic":"Focus",d.meters[14+band]);else std::snprintf(t,sizeof(t),"Focus OFF");label(g,mRECT,t,11,on?foam:ink);}
};
class Listen final:public IControl {
  MB4Dynamics& p;int band;
public:
  Listen(const IRECT& r,MB4Dynamics& plug,int b):IControl(r),p(plug),band(b){}
  void OnMouseDown(float,float,const IMouseMod& m) override {if(m.L){p.effectAudit.store(0);int old=p.audition.load();p.audition.store(old==band?-1:band);SetDirty(false);}}
  bool IsDirty() override {return true;}
  void Draw(IGraphics& g) override {bool on=p.audition.load()==band;g.FillRect(on?colors[band]:grid,mRECT);label(g,mRECT,on?"LISTENING - click to exit":"Listen detector",12,on?foam:ink);}
};
// Display lifetime is tied to the graph, with shared ownership by all meters.
class GraphOwner final:public IControl {
  std::shared_ptr<Display> state;
public:GraphOwner(const IRECT& r,std::shared_ptr<Display> v):IControl(r),state(std::move(v)){SetIgnoreMouse(true);}void Draw(IGraphics&)override{}
};
// Static non-interactive tiles and porcelain tub rim, behind controls.
class BathBackground final:public IControl {
  IBitmap tiles;
public:BathBackground(const IRECT& r,const IBitmap& art):IControl(r),tiles(art){SetIgnoreMouse(true);}
  void Draw(IGraphics& g)override{
    if(tiles.IsValid())g.DrawFittedBitmap(tiles,mRECT);else g.FillRect(bg,mRECT);
    // Front-facing section: the open cavity spans the full usable plot.
    auto shape=[&](const IColor& color,std::initializer_list<std::array<float,2>> points){g.PathClear();bool first=true;for(auto p:points){if(first){g.PathMoveTo(p[0],p[1]+24);first=false;}else g.PathLineTo(p[0],p[1]+24);}g.PathClose();g.PathFill(color);};
    g.FillRoundRect(IColor(65,28,55,48),IRECT(72,493,968,499),4);
    auto foot=[&](float x){const IColor shadow(255,116,88,45),brass(255,193,154,79),light(255,237,208,136);
      shape(shadow,{{x-25,450},{x-17,446},{x,443},{x+17,446},{x+25,450},{x+18,457},{x+7,459},{x+6,465},{x+12,469},{x-12,469},{x-6,465},{x-7,459},{x-18,457}});
      for(int i=-3;i<=3;++i)g.FillCircle(brass,x+i*5.5f,471+float(i*i)*.65f,6.2f);
      shape(brass,{{x-19,449},{x+19,449},{x+14,455},{x+5,459},{x+4,465},{x+9,468},{x-9,468},{x-4,465},{x-5,459},{x-14,455}});
      for(int i=-3;i<=3;++i)line(g,i%2?shadow:light,x+i*5.f,472+float(i*i)*.6f,x,482,1.2f);g.FillCircle(light,x,482,2.8f);
    };
    // Outer shell, porcelain cut wall and flat interior; no rectangular chart border.
    shape(IColor(255,153,178,174),{{7,108},{1033,108},{1028,282},{1020,390},{1008,438},{992,455},{965,461},{75,461},{48,455},{32,438},{20,390},{12,282}});
    shape(IColor(255,235,239,234),{{11,109},{1029,109},{1025,282},{1016,389},{1004,435},{989,451},{963,457},{77,457},{51,451},{36,435},{24,389},{15,282}});
    shape(tub,{{16,110},{1024,110},{1021,282},{1013,389},{1008,428},{1002,440},{994,447},{981,451},{59,451},{46,447},{38,440},{32,428},{27,389},{19,282}});
    g.FillRoundRect(IColor(255,181,199,194),IRECT(4,126,1036,139),7);g.FillRoundRect(tub,IRECT(6,125,1034,135),6);
    // The porcelain front cut edge lies beneath the graph, not around it.
    g.FillRoundRect(IColor(255,248,248,241),IRECT(48,470,992,481),5);line(g,IColor(255,255,255,255),74,477,966,477,2);foot(122);foot(918);

  }
};
class Plaque final:public IControl {std::string caption;float size;IColor color;
public:Plaque(const IRECT& r,const char* s,float sz,const IColor& c):IControl(r),caption(s),size(sz),color(c){SetIgnoreMouse(true);}void Draw(IGraphics& g)override{plaque(g,mRECT,caption.c_str(),size,color);}};
class Wordmark final:public IControl {IBitmap art;bool displayFont;
public:Wordmark(const IRECT& r,const IBitmap& a,bool font):IControl(r),art(a),displayFont(font){SetIgnoreMouse(true);}void Draw(IGraphics& g)override{
    g.FillRoundRect(panel,mRECT,8);if(art.IsValid())g.DrawFittedBitmap(art,IRECT(mRECT.L+4,mRECT.T+3,mRECT.L+39,mRECT.B-3));
    g.DrawText(IText(22,ink,displayFont?"DuckDisplay":"DuckText"),"Rubber Duck",IRECT(mRECT.L+40,mRECT.T,mRECT.R-1,mRECT.T+24));
    label(g,IRECT(mRECT.L+40,mRECT.T+22,mRECT.R-1,mRECT.B),"COMPRESSOR  /  " PLUG_VERSION_STR,10,muted);
  }};
inline void layout(MB4Dynamics& p,IGraphics* g){
  g->AttachPanelBackground(bg);g->LoadFont("Roboto-Regular",ROBOTO_FN);
  if(!g->LoadFont("DuckText","Roboto",ETextStyle::Bold)&&!g->LoadFont("DuckText","Arial",ETextStyle::Bold))g->LoadFont("DuckText",ROBOTO_FN);
  const bool displayFont=g->LoadFont("DuckDisplay","Comic Sans MS",ETextStyle::Bold);
  const IBitmap art=g->LoadBitmap("duck.png",1,false,1);
  const IBitmap tiles=g->LoadBitmap("bath-tiles.png",1,false,1);
  const IBitmap soap=g->LoadBitmap("soap-bubble.png",1,false,1);
  g->AttachControl(new BathBackground(IRECT(0,0,PLUG_WIDTH,PLUG_HEIGHT),tiles));g->SetScaleConstraints(.5f,1.25f);g->AttachCornerResizer(EUIResizerMode::Scale,false);
  if(!p.analysisDisplay)p.analysisDisplay=std::make_shared<Display>();auto d=p.analysisDisplay;d->detach();d->attached=true;p.telemetry.setVisualsRequested(true);g->AttachControl(new GraphOwner(IRECT(0,0,1,1),d));
  auto title=[&](IRECT r,const char* s,int size,const IColor& c=ink){g->AttachControl(new Plaque(r,s,float(size),c));};
  auto style=[&](const IColor& c){return DEFAULT_STYLE.WithColor(kBG,panel).WithColor(kFG,grid).WithColor(kPR,c).WithColor(kX1,c).WithColor(kFR,muted).WithLabelText(text(16).WithVAlign(EVAlign::Top)).WithValueText(text(16).WithVAlign(EVAlign::Bottom)).WithDrawShadows(false);};
  auto knob=[&](IRECT r,int param,const char* s,const IColor& c){g->AttachControl(new PorcelainKnob(r,param,s,style(c)));};
  g->AttachControl(new SettingsMenu(IRECT(12,10,125,42),p,*d));
  d->strengthControl=g->AttachControl(new StrengthControl(IRECT(12,44,320,69),p,*d));d->strengthControl->Hide(true);d->syncStrength(p);
  g->AttachControl(new Wordmark(IRECT(130,4,320,43),art,displayFont));
  title(IRECT(330,5,452,25),"INPUT PEAK L/R",12,muted);title(IRECT(462,5,584,25),"OUTPUT PEAK L/R",12,muted);title(IRECT(594,5,716,25),"SIDECHAIN L/R",12,scColor);
  g->AttachControl(new Meter(IRECT(330,29,452,72),*d,0,2,accent));g->AttachControl(new Meter(IRECT(462,29,584,72),*d,2,2,accent));g->AttachControl(new Meter(IRECT(594,29,716,72),*d,8,2,scColor));
  d->mainInstrumentControl=g->AttachControl(new InstrumentSelect(IRECT(12,70,161,92),p,*d,false));
  d->sideInstrumentControl=g->AttachControl(new InstrumentSelect(IRECT(164,70,320,92),p,*d,true));d->sideInstrumentControl->Hide(true);d->syncStrength(p);
  g->AttachControl(new CompressionStyleSelect(IRECT(330,73,716,92),p,*d));
  g->AttachControl(new LearnStatus(IRECT(12,94,455,110),*d,p));
  g->AttachControl(new SideStatus(IRECT(460,94,725,110),*d));
  knob(IRECT(751,4,859,86),MasterMix,"MASTER MIX",accent);knob(IRECT(896,4,1004,86),Output,"OUTPUT GAIN",accent);
  auto* presetList=new PresetList(p,*d);g->AttachControl(new PresetSelect(IRECT(751,89,890,109),*d,presetList));g->AttachControl(new PresetSave(IRECT(894,89,1004,109),p,*d));
  title(IRECT(12,111,220,127),"INPUT / FOAM + TRACE",12,ink);title(IRECT(220,111,455,127),"OUTPUT / WATER (pre gain)",12,outColor);title(IRECT(455,111,720,127),"SIDECHAIN (purple, inverted)",12,scColor);title(IRECT(720,111,1025,127),"Focus: drag Hz/dB | wheel Q | middle width",10,targetColor);
  d->graphControl=g->AttachControl(new Graph(IRECT(plotL,plotT,plotR,plotB),p,*d,art,soap));
  const char* fields[]={"Threshold","Ratio","Attack","Release","Knee","Makeup Gain","Range","Band Mix"};
  const char* names[4][4]={{"FULL RANGE","","",""},{"LOW","HIGH","",""},{"LOW","MID","HIGH",""},{"LOW","LOW MID","HIGH MID","HIGH"}};
  for(int n=1;n<=4;++n){auto attach=[&](IControl* c){g->AttachControl(c);d->controls[n-1].push_back(c);};
    const float w=1024.f/n;
    for(int b=0;b<n;++b){float x=8+b*w;auto c=colors[b];float right=x+w-8;attach(new Plaque(IRECT(x,498,right-91,520),names[n-1][b],17,bandInk[b]));attach(new SpectralToggle(IRECT(right-88,499,right-2,519),p,*d,b));attach(new Meter(IRECT(x+12,521,right-12,548),*d,4+b,1,c,true));
      attach(new DetectorSelect(IRECT(x+4,550,right-4,574),p,*d,b));
      attach(new PorcelainSurface(IRECT(x,576,right,708)));
      for(int f=0;f<8;++f){float cell=(right-x)/4,xx=x+cell*(f%4),yy=576+66*(f/4);auto compact=style(c).WithLabelText(text(n==4?14:15).WithVAlign(EVAlign::Top)).WithValueText(text(n==4?15:16).WithVAlign(EVAlign::Bottom));attach(new PorcelainKnob(IRECT(xx,yy,xx+cell,yy+66),idx(b,f),n==4?(f==0?"Thresh.":f==5?"Makeup":f==7?"Mix":fields[f]):fields[f],compact,false));}
      float cell=(right-x)/3;
      attach(new PorcelainSurface(IRECT(x,711,right,757)));
      attach(new PorcelainKnob(IRECT(x,711,x+cell,757),idx(b,Mode),"Peak/RMS",style(c),false));
      attach(new PorcelainToggle(IRECT(x+cell,711,x+2*cell,757),idx(b,Bypass),"Bypass",style(c),false));
      attach(new PorcelainToggle(IRECT(x+2*cell,711,right,757),idx(b,Solo),"Solo",style(c),false));
      attach(new FocusToggle(IRECT(x+5,759,x+(right-x)*.5f-2,776),p,*d,b));attach(new Listen(IRECT(x+(right-x)*.5f+2,759,right-5,776),p,b));
      const int extraParams[]={autoMakeupIdx(b),glueIdx(b),warmthIdx(b),detailIdx(b)};const char* extraLabels[]={"Recovery","Glue","Saturation","Lift"};cell=(w-8)/4;
      attach(new PorcelainSurface(IRECT(x,778,right,842)));
      for(int k=0;k<4;++k){auto compact=style(c).WithLabelText(text(n==4?14:15).WithVAlign(EVAlign::Top)).WithValueText(text(n==4?15:16).WithVAlign(EVAlign::Bottom));attach(new PorcelainKnob(IRECT(x+k*cell,778,k==3?right:x+(k+1)*cell,842),extraParams[k],n==4&&k==2?"Sat.":extraLabels[k],compact,false));}
    }
  }
  g->AttachControl(presetList);presetList->Hide(true);
  d->syncCount(p);
  g->SetDisplayTickFunc([d,&p,g,seen=WindowScalePreference::scale()]() mutable {const float chosen=WindowScalePreference::scale();if(chosen!=seen){seen=chosen;if(std::abs(g->GetDrawScale()-chosen)>.005f)g->Resize(PLUG_WIDTH,PLUG_HEIGHT,chosen,true);}d->pump(p);});
}
}
