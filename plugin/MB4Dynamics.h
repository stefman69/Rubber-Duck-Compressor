#pragma once
#include "IPlug_include_in_plug_hdr.h"
#include "DSP/Engine.h"
#include "DSP/Channels.h"
#include "DSP/Telemetry.h"
#include "DSP/Learn.h"
#include "DSP/AutoLearn.h"
#include <memory>
namespace mb4ui {struct Display;}
using namespace iplug;
enum Param { X1,X2,X3,Output,BandStart };
enum Field { Threshold,Ratio,Attack,Release,Knee,Makeup,Range,Mix,Detector,Mode,Bypass,Solo,Fields };
constexpr int idx(int b,int f){return BandStart+b*Fields+f;}
// Append only: preserve R001 parameter indices 0 through 51.
constexpr int MasterMix=BandStart+4*Fields;
constexpr int BandCount=MasterMix+1;
enum FocusField {FocusEnable,FocusHz,FocusQ,FocusDepth,FocusFields};
constexpr int focusIdx(int b,int f){return BandCount+1+b*FocusFields+f;}
constexpr int FocusWidthStart=BandCount+1+4*FocusFields;constexpr int widthIdx(int b){return FocusWidthStart+b;}constexpr int FocusShapeStart=FocusWidthStart+4;constexpr int shapeIdx(int b){return FocusShapeStart+b;}constexpr int FocusThresholdStart=FocusShapeStart+4;constexpr int focusThresholdIdx(int b){return FocusThresholdStart+b;}constexpr int FocusRatioStart=FocusThresholdStart+4;constexpr int focusRatioIdx(int b){return FocusRatioStart+b;}constexpr int SpectralStart=FocusRatioStart+4;constexpr int spectralIdx(int b){return SpectralStart+b;}constexpr int GlueStart=SpectralStart+4;constexpr int glueIdx(int b){return GlueStart+b;}constexpr int AutoMakeupStart=GlueStart+4;constexpr int autoMakeupIdx(int b){return AutoMakeupStart+b;}constexpr int WarmthStart=AutoMakeupStart+4;constexpr int warmthIdx(int b){return WarmthStart+b;}constexpr int AutoExtrasStart=WarmthStart+4;constexpr int AutoGlue=AutoExtrasStart,AutoRecovery=AutoExtrasStart+1,AutoWarmth=AutoExtrasStart+2;constexpr int WideStart=AutoExtrasStart+3;constexpr int wideIdx(int b){return WideStart+b;}constexpr int ManualFocusStart=WideStart+4;constexpr int manualFocusIdx(int b){return ManualFocusStart+b;}constexpr int FixedFocusStart=ManualFocusStart+4;constexpr int fixedFocusIdx(int b){return FixedFocusStart+b;}constexpr int MainInstrument=FixedFocusStart+4, SideInstrument=MainInstrument+1, DetailStart=SideInstrument+1, GlueLink=DetailStart+4, DetectorHP=GlueLink+1, DetectorLP=DetectorHP+1, SaturationStyle=DetectorLP+1, SaturationOS=SaturationStyle+1, PeakProtection=SaturationOS+1, CompressionStyle=PeakProtection+1, AppliedDynamics=CompressionStyle+1, PeakAlgorithm=AppliedDynamics+1, AppliedSideDynamics=PeakAlgorithm+1, NumParams=AppliedSideDynamics+1;constexpr int detailIdx(int b){return DetailStart+b;}static_assert(FocusThresholdStart==78 && SpectralStart==86 && GlueStart==90 && AutoMakeupStart==94 && WarmthStart==98 && AutoExtrasStart==102 && WideStart==105 && ManualFocusStart==109 && FixedFocusStart==113 && MainInstrument==117 && SideInstrument==118 && DetailStart==119 && GlueLink==123 && DetectorHP==124 && DetectorLP==125 && SaturationStyle==126 && SaturationOS==127 && PeakProtection==128 && CompressionStyle==129 && AppliedDynamics==130 && PeakAlgorithm==131 && AppliedSideDynamics==132 && NumParams==133,"append-only parameter layout");
class MB4Dynamics final : public Plugin {
public:
  MB4Dynamics(const InstanceInfo& info);
  int UnserializeState(const IByteChunk& chunk,int startPos) override;
  mb4::Telemetry telemetry;
  mb4::Learner learner;
  // Main-thread preferences and one-shot state; not part of saved parameter IDs.
  bool autoApplyLearn=mb4::AutoLearnPreference::load(), learnAttempted=false;
  mb4::SourceWatch sourceWatch;
  mb4::Strength strength=mb4::AutoLearnPreference::loadStrength();
  bool externalSeen=false;
  bool setStrength(mb4::Strength s){strength=s;return mb4::AutoLearnPreference::saveStrength(s);}
  bool setAutoApplyLearn(bool enabled){autoApplyLearn=enabled;return mb4::AutoLearnPreference::save(enabled);}
  // Successful host state loads invalidate recommendations, even identical values.
  std::atomic<unsigned> restoredState{0};
  std::atomic<int> audition{-1};
  std::atomic<int> effectAudit{0},effectAuditMilliDb{-120000};
  // Only explicit UI audition requests allocate the comparison engine.
  bool selectEffectAudit(int mode);
  std::atomic<bool> acceptMirroredAux{false};
#if IPLUG_EDITOR
  std::shared_ptr<mb4ui::Display> analysisDisplay;
  void OnIdle() override;
  void OnUIClose() override;
#endif
#if IPLUG_DSP
  void OnReset() override;
  void syncLimiterLatency();
  void ProcessBlock(sample** inputs,sample** outputs,int nFrames) override;
  void GetBusName(ERoute direction,int busIdx,int nBuses,WDL_String& str) const override;
private:
  std::atomic<int> activePeakAlgorithm{0};
  mb4::Engine engine; mb4::EngineCore analysisEngine; mb4::InternalDetectorProbe learnProbe;
  std::unique_ptr<mb4::EffectAudit> auditOwner; // main-thread ownership, stable until instance destruction
  std::atomic<mb4::EffectAudit*> publishedAudit{nullptr};
  mb4::EffectAudit* activeAudit=nullptr; // audio-thread only
  static_assert(std::atomic<mb4::EffectAudit*>::is_always_lock_free,"lock-free audit publication required");
  unsigned analysisToken=0,analysisRoute=0,analysisEpoch=0;int analysisCount=0;std::array<double,3> analysisCross{};
  mb4::AuxIdentity auxIdentity;
#endif
};
