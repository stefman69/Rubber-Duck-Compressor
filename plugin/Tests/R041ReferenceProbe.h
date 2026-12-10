#pragma once
// Frozen R040 detector probe for equivalence tests.
namespace mb4 {
class ReferenceProbe {
  // Preserve the independent pre-optimization detector recurrence in this
  // test only. Production SpectralCell no longer owns these state arrays.
  struct ReferenceCell : SpectralCell {
    std::array<std::array<Biquad,2>,2> detector{};
    double peak=0.;
  };
  std::array<ReferenceCell,spectralCells> cells{};
  int valid=0,hop=48,phase=0,count=0; double rate=48000;
  std::array<double,3> cross{}; Quad held{};
public:
  void reset(double sr){rate=sr;valid=phase=count=0;held={};hop=std::max(16,int(sr*.001));for(int i=0;i<spectralCells;++i){const double f=spectralHz(i);if(f>=sr*.45)break;auto& c=cells[i];c={};c.configure(f,sr,true);++valid;}}
  Quad tick(double l,double r,const std::array<double,3>& x,int n){
    if(count!=n||cross!=x){count=n;cross=x;phase=0;held={};for(int i=0;i<valid;++i){auto& c=cells[i];c.owner=bandAt(c.hz,x,n);c.detector={};c.peak=0.;}}
    for(int i=0;i<valid;++i){auto& c=cells[i];double v[2]={l,r};for(int ch=0;ch<2;++ch)for(auto& f:c.detector[ch])v[ch]=f.tick(v[ch],c.detectorCoeff);c.peak=std::max(c.peak*c.peakDecay,std::max(std::abs(v[0]),std::abs(v[1])));}
    if(++phase>=hop){phase=0;held={};for(int i=0;i<valid;++i){const auto& c=cells[i];const auto p=internalLocalPeak(c.peak,i?cells[i-1].peak:0.,i+1<valid?cells[i+1].peak:0.,i&&i+1<valid);if(p.amplitude==0.)continue;double strongest=c.peak;for(int j=std::max(0,i-6);j<=std::min(valid-1,i+6);++j)strongest=std::max(strongest,cells[j].peak); // full-weight maxima only, avoiding leakage-driven calibration
      if(c.peak>=strongest*amp(-2.))held[c.owner]=std::max(held[c.owner],p.amplitude);}}
    return held;
  }
};
}
