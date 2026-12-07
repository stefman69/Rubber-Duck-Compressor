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
constexpr int FocusWidthStart=BandCount+1+4*FocusFields;constexpr int widthIdx(int b){return FocusWidthStart+b;}constexpr int FocusShapeStart=FocusWidthStart+4;constexpr int shapeIdx(int b){return FocusShapeStart+b;}constexpr int FocusThresholdStart=FocusShapeStart+4;constexpr int focusThresholdIdx(int b){return FocusThresholdStart+b;}constexpr int FocusRatioStart=FocusThresholdStart+4;constexpr int focusRatioIdx(int b){return FocusRatioStart+b;}constexpr int SpectralStart=FocusRatioStart+4;constexpr int spectralIdx(int b){return SpectralStart+b;}constexpr int GlueStart=SpectralStart+4;constexpr int glueIdx(int b){return GlueStart+b;}constexpr int AutoMakeupStart=GlueStart+4;constexpr int autoMakeupIdx(int b){return AutoMakeupStart+b;}constexpr int WarmthStart=AutoMakeupStart+4;constexpr int warmthIdx(int b){return WarmthStart+b;}constexpr int AutoExtrasStart=WarmthStart+4;constexpr int AutoGlue=AutoExtrasStart,AutoRecovery=AutoExtrasStart+1,AutoWarmth=AutoExtrasStart+2;constexpr int WideStart=AutoExtrasStart+3;constexpr int wideIdx(int b){return WideStart+b;}constexpr int NumParams=WideStart+4;static_assert(FocusThresholdStart==78 && SpectralStart==86 && GlueStart==90 && AutoMakeupStart==94 && WarmthStart==98 && AutoExtrasStart==102 && WideStart==105 && NumParams==109,"append-only parameter layout");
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
  std::atomic<bool> acceptMirroredAux{false};
#if IPLUG_EDITOR
  std::shared_ptr<mb4ui::Display> analysisDisplay;
  void OnIdle() override;
  void OnUIClose() override;
#endif
#if IPLUG_DSP
  void OnReset() override;
  void ProcessBlock(sample** inputs,sample** outputs,int nFrames) override;
  void GetBusName(ERoute direction,int busIdx,int nBuses,WDL_String& str) const override;
private:
  mb4::Engine engine,analysisEngine; mb4::EffectAudit outputAudit; mb4::InternalDetectorProbe learnProbe;
  unsigned analysisToken=0,analysisRoute=0,analysisEpoch=0;int analysisCount=0;std::array<double,3> analysisCross{};
  mb4::AuxIdentity auxIdentity;
#endif
};
