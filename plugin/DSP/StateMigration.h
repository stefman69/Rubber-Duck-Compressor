#pragma once
#include <array>
#include <cmath>
#include <cstdint>
namespace mb4 {
// Parameter-only state, optionally followed by the VST3 bypass word.
// Preserve R025 conventional sidechain and later added features off.
inline constexpr int stateParamCount=133;
inline constexpr std::array<int,20> supportedStateCounts{{86,90,94,98,102,105,109,113,117,119,123,124,126,127,128,129,130,131,132,stateParamCount}};
inline int stateCount(int bytes) noexcept {
  for(int n:supportedStateCounts){const int body=n*int(sizeof(double));if(bytes==body||bytes==body+int(sizeof(std::int32_t)))return n;}return -1;
}
template<class Chunk,class Decode>
int restoreParameterState(const Chunk& chunk,int start,Decode decode){
  const int size=chunk.Size();if(start<0||start>size)return -1;
  const int count=stateCount(size-start);if(count<0)return -1;
  Chunk padded;
  for(int i=0;i<count;++i){double value=0.;const int pos=start+i*int(sizeof(double));
    if(chunk.Get(&value,pos)!=pos+int(sizeof(double))||!std::isfinite(value))return -1;
    if(count!=stateParamCount)padded.Put(&value);
  }
  if(count==stateParamCount)return decode(chunk,start);
  const double off=0.;for(int i=count;i<stateParamCount;++i)padded.Put(&off);
  const int expected=stateParamCount*int(sizeof(double));
  if(padded.Size()!=expected||decode(padded,0)!=expected)return -1;
  return start+count*int(sizeof(double));
}
}
