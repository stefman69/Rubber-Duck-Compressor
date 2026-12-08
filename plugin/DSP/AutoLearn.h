#pragma once
#include "Telemetry.h"
#include "Learn.h"
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <system_error>
#include <mutex>
namespace mb4 {
// User preference, not an automatable parameter or a project-specific setting.
// Called only during instance construction or an explicit UI menu action.
class AutoLearnPreference {
  static std::filesystem::path env(const char* key){
#ifdef _WIN32
    // Use the wide environment on Windows for non-ASCII user profile names.
    std::wstring w;for(;*key;++key)w.push_back(wchar_t(*key));
    const auto* v=_wgetenv(w.c_str());return v&&*v?std::filesystem::path(v):std::filesystem::path{};
#else
    const auto* v=std::getenv(key);return v&&*v?std::filesystem::path(v):std::filesystem::path{};
#endif
  }
  static std::mutex& lock(){static std::mutex m;return m;}
public:
  static std::filesystem::path path(){
#ifdef _WIN32
    auto p=env("APPDATA");if(p.empty())p=env("LOCALAPPDATA");
#elif defined(__APPLE__)
    auto p=env("HOME");if(!p.empty())p/="Library/Application Support";
#else
    auto p=env("XDG_CONFIG_HOME");if(p.empty()){p=env("HOME");if(!p.empty())p/=".config";}
#endif
    return p.empty()?p:p/"MB4Audio"/"MB4Dynamics"/"auto-apply.txt";
  }
  static bool load(const std::filesystem::path& p=path()) noexcept {try{std::lock_guard<std::mutex> g(lock());if(p.empty())return false;std::ifstream f(p);std::string s;return bool(std::getline(f,s))&&s=="auto_apply=1";}catch(...){return false;}}
  static bool save(bool enabled,const std::filesystem::path& p=path()) noexcept {try{std::lock_guard<std::mutex> g(lock());if(p.empty())return false;std::error_code ec;std::filesystem::create_directories(p.parent_path(),ec);if(ec)return false;auto temp=p;temp+=".tmp";{std::ofstream f(temp,std::ios::trunc);if(!f)return false;f<<(enabled?"auto_apply=1\n":"auto_apply=0\n");f.flush();if(!f)return false;}std::filesystem::rename(temp,p,ec);if(ec){std::error_code unused;std::filesystem::remove(temp,unused);return false;}return true;}catch(...){return false;}}
  static std::filesystem::path strengthPath(){auto p=path();return p.empty()?p:p.parent_path()/"auto-strength.txt";}
  static Strength loadStrength(const std::filesystem::path& p=strengthPath()) noexcept {try{std::lock_guard<std::mutex> g(lock());std::ifstream f(p);int v=1;if(f>>v&&v>=0&&v<strengthCount)return Strength(v);}catch(...){}return Strength::Moderate;}
  static bool saveStrength(Strength s,const std::filesystem::path& p=strengthPath()) noexcept {try{std::lock_guard<std::mutex> g(lock());if(p.empty())return false;std::error_code ec;std::filesystem::create_directories(p.parent_path(),ec);if(ec)return false;auto temp=p;temp+=".tmp";{std::ofstream f(temp,std::ios::trunc);f<<int(s)<<'\n';f.flush();if(!f)return false;}std::filesystem::rename(temp,p,ec);if(ec){std::error_code ignored;std::filesystem::remove(temp,ignored);}return !ec;}catch(...){return false;}}
};
// UI-thread source tracker. Host bus generation is authoritative for observed
// activation/layout changes; spectrum changes are a conservative heuristic only.
// Silence, playback pauses and input level changes are not source changes.
class SourceWatch {
  using Fingerprint=std::array<double,10>;
  Fingerprint base{},sum{},candidate{};double seconds=0;int streak=0;bool haveBase=false,haveRoute=false;unsigned route=0;
  static double distance(const Fingerprint& a,const Fingerprint& b){double d=0;for(size_t i=0;i<a.size();++i)d+=std::abs(a[i]-b[i]);return d*.5;}
  void clearFingerprint(){base={};sum={};candidate={};seconds=0;streak=0;haveBase=false;}
public:
  bool observeRoute(unsigned generation){if(!haveRoute){haveRoute=true;route=generation;return false;}if(route==generation)return false;route=generation;clearFingerprint();return true;}
  bool observeSpectrum(const std::array<float,Bins>& spectrum,double rate){
    if(!(rate>=8000&&std::isfinite(rate)))return false;
    Fingerprint f{};double total=0,strongest=-160;
    for(int i=1;i<Bins;++i){double hz=i*rate/FFTSize;if(hz<20||hz>20000)continue;double db=spectrum[i];if(!std::isfinite(db)||db< -100)continue;strongest=std::max(strongest,db);const auto band=std::min(9,std::max(0,int(std::log(hz/20.)/std::log(1000.)*10)));const auto power=std::pow(10.,db/10.);f[band]+=power;total+=power;}
    if(total<1e-7||strongest< -65)return false;
    for(size_t i=0;i<f.size();++i)sum[i]+=f[i]/total;
    seconds+=FFTSize/rate;if(seconds<.8)return false;
    double norm=0;for(auto v:sum)norm+=v;for(auto& v:sum)v/=norm;f=sum;sum={};seconds=0;
    if(!haveBase){base=f;haveBase=true;return false;}
    const double d=distance(base,f);
    if(d<.65){streak=0;for(size_t i=0;i<f.size();++i)base[i]=.9*base[i]+.1*f[i];return false;}
    if(streak==0||distance(candidate,f)>.30){candidate=f;streak=1;return false;}
    ++streak;for(size_t i=0;i<f.size();++i)candidate[i]=.75*candidate[i]+.25*f[i];
    if(streak<3)return false;
    base=candidate;streak=0;return true;
  }
};
}
