#pragma once
#include <algorithm>
#include <atomic>
#include <chrono>
#include <mutex>
#include <cmath>
#include <filesystem>
#include <fstream>
#include "DuckAsset.h"
#include "BathArt.h"
namespace mb4ui {
// Pure presentation state. Never read by the DSP, never updates parameters.
// Display scales only: reserve more height for audible water and less for
// inverted trigger. Tick labels, hit positions and traces share these maps.
inline double waterPosition(double db){
  if(db<-90.)return .08*std::clamp((db+120.)/30.,0.,1.);
  if(db<-24.)return .08+.78*std::clamp((db+90.)/66.,0.,1.);
  return .86+.14*std::clamp((db+24.)/36.,0.,1.);
}
inline double triggerPosition(double db){return .70*waterPosition(db);}
inline float duckAnchor(float x,float left,float right,float halfWidth){
  const float pad=halfWidth+3.f;
  return right-left>=2*pad?std::clamp(x,left+pad,right-pad):(left+right)*.5f;
}
struct DuckMotion {
  bool initialized=false;
  float y=0,angle=0;
  void clear(){initialized=false;y=angle=0;}
  void advance(float targetY,float dt){
    if(!std::isfinite(targetY)) {clear();return;}
    if(!initialized){initialized=true;y=targetY;angle=0;return;}
    dt=std::clamp(dt,0.f,.10f); if(dt<=0)return;
    const float previous=y;
    y+=(targetY-y)*(1.f-std::exp(-dt/.085f));
    const float tilt=std::clamp((y-previous)/dt*.06f,-15.f,15.f);
    angle+=(tilt-angle)*(1.f-std::exp(-dt/.12f));
  }
};
// Small bounded decorative bobbing, anchored to the exact input trace.
// No particles, allocations, random generation or audio-thread state.
struct BubbleMotion {
  float phase=0;
  void advance(bool playing,float dt){
    if(!playing){phase=0;return;}
    if(!std::isfinite(dt))return;
    phase=std::fmod(phase+std::clamp(dt,0.f,.1f),125.663706f);
  }
  struct Pose {float dx,dy,radius;};
  Pose pose(int i)const{
    const float offset=i*2.39996323f;
    return {1.6f*std::sin(phase*1.7f+offset),-2.f+2.7f*std::sin(phase*2.2f+offset),4.5f+2.2f*(.5f+.5f*std::sin(offset*1.7f))};
  }
};
// R016: fixed-size, UI-only foam clusters. Peak strength uses the original
// spectrum; all sprites are anchored to the measured output waterline.
struct FoamCluster {
  static constexpr int anchors=36, layers=3, maxSprites=anchors*layers;
  struct Sprite {float dx,dy,radius;};
  static float strength(float db,float neighborDb){
    if(!std::isfinite(db)||db<=-100.f)return 0.f;
    const float level=std::clamp((db+76.f)/56.f,0.f,1.f);
    const float peak=std::clamp((db-neighborDb)/18.f,0.f,1.f);
    return std::clamp(.78f*level+.22f*peak,0.f,1.f);
  }
  static float backboneHeight(float strength){return 1.4f+6.6f*std::clamp(strength,0.f,1.f);}
  static Sprite sprite(float strength,int anchor,int layer,const BubbleMotion& motion){
    const float s=std::clamp(strength,0.f,1.f);
    if(s<.075f)return {0,0,0};
    const auto m=motion.pose(anchor*layers+layer);
    const float stagger=(anchor%2?1.f:-1.f);
    float r=0,x=0,lift=0;
    if(layer==0){r=3.0f+6.5f*s;x=-4.f*stagger;lift=r*.74f;}
    else if(layer==1&&s>.28f){r=(3.2f+6.0f*s)*std::clamp((s-.28f)/.20f,0.f,1.f);x=5.5f*stagger;lift=r*.82f+2.f*s;}
    else if(layer==2&&s>.56f){r=(6.0f+7.0f*s)*std::clamp((s-.56f)/.24f,0.f,1.f);x=1.5f*stagger;lift=4.f+6.f*s+r*.65f;}
    if(r<1.5f)return {0,0,0};
    // Small continuous movement; never let a sprite center sink under water.
    return {x+m.dx,-std::max(r*.60f,lift+m.dy*.45f),r};
  }
};
// R019: foam occupies the actual space between measured input and output.
// Fixed number of anchors and a bounded number of layers; no particle heap.
struct GapFoam {
  static constexpr int anchors=84,layers=10,maxSprites=anchors*layers;
  static float gap(float inputY,float outputY){return std::max(0.f,outputY-inputY);}
  static int count(float h){return h<3?0:std::clamp(int(std::ceil(h/9.f)),1,layers);}
  static float backbone(float h){return std::min(h,std::clamp(h*.24f,1.4f,13.f));}
  static FoamCluster::Sprite sprite(float h,int anchor,int layer,const BubbleMotion& motion){
    const int n=count(h);if(layer>=n)return {0,0,0};const auto m=motion.pose(anchor*layers+layer);
    const float cell=h/n;const bool accent=(anchor*7+layer*3)%23==0&&h>12.f;const float r=std::min(h*.49f,accent?13.f:7.8f+1.2f*std::sin(anchor*2.1f+layer*1.7f));
    const float stagger=((anchor+layer)%2?1.f:-1.f);
    const float lift=std::clamp((layer+.5f)*cell+m.dy*.28f,r,h-r);
    return {stagger*2.6f+m.dx,-lift,r};
  }
};
// Application-wide editor preference, independent of project parameters.
struct WindowScalePreference {
  static std::filesystem::path path(){
#ifdef MB4_WINDOW_SCALE_TEST
    // Never overwrite a real user's global preference during build tests.
    static const auto p=std::filesystem::temp_directory_path()/("rubber-duck-scale-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))/"window-scale.txt";return p;
#else
    auto p=mb4::AutoLearnPreference::path();return p.empty()?p:p.parent_path()/"window-scale.txt";
#endif
  }
  static bool valid(int n){return n==50||n==65||n==75||n==85||n==100||n==115||n==125;}
  static int read(const std::filesystem::path& p=path()) noexcept {try{std::ifstream f(p);int n=100;return (f>>n)&&valid(n)?n:100;}catch(...){return 100;}}
  static std::atomic<int>& shared(){static std::atomic<int> v{read()};return v;}
  static float scale(){return shared().load(std::memory_order_relaxed)*.01f;}
  static bool set(int n,const std::filesystem::path& p=path()) noexcept {if(!valid(n))return false;try{static std::mutex lock;std::lock_guard<std::mutex> g(lock);shared().store(n,std::memory_order_relaxed);if(p.empty())return false;std::error_code ec;std::filesystem::create_directories(p.parent_path(),ec);if(ec)return false;auto temp=p;temp+=".tmp";{std::ofstream f(temp,std::ios::trunc);if(!f)return false;f<<n<<'\n';f.flush();if(!f)return false;}std::filesystem::rename(temp,p,ec);if(ec){std::error_code ignored;std::filesystem::remove(temp,ignored);}return !ec;}catch(...){return false;}}
};
struct DuckPreference {
  static std::filesystem::path path(){auto p=mb4::AutoLearnPreference::path();return p.empty()?p:p.parent_path()/"show-ducks.txt";}
  static bool load(const std::filesystem::path& p=path()) noexcept {try{std::ifstream f(p);int v=1;return !(f>>v)||v!=0;}catch(...){return true;}}
  static bool save(bool show,const std::filesystem::path& p=path()) noexcept {try{if(p.empty())return false;std::error_code ec;std::filesystem::create_directories(p.parent_path(),ec);if(ec)return false;std::ofstream f(p,std::ios::trunc);f<<(show?1:0)<<'\n';f.flush();return bool(f);}catch(...){return false;}}
};
}
