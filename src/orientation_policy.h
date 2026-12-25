#pragma once
#include <cmath>
#include <cstdint>

// Four upright screen directions; flat, diagonal, and moving poses retain
// the current view. A stable new pose must persist for 350 ms.
class FourWayOrientation {
  bool sampled=false, pending=false;
  uint8_t candidate=0;
  float filteredX=0, filteredY=0;
  uint32_t candidateAt=0;
public:
  uint8_t rotation=0;
  void cancelPending() { pending=false; }
  bool update(float x,float y,float z,float gx,float gy,float gz,uint32_t now,bool buttonDown) {
    if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(z)||
       !std::isfinite(gx)||!std::isfinite(gy)||!std::isfinite(gz)) { cancelPending(); return false; }
    if(!sampled) { filteredX=x; filteredY=y; sampled=true; }
    filteredX+=0.25f*(x-filteredX); filteredY+=0.25f*(y-filteredY);
    float norm=std::sqrt(x*x+y*y+z*z);
    float spin=std::sqrt(gx*gx+gy*gy+gz*gz);
    auto direction=[](float a,float b) -> int {
      if(std::fabs(b)>0.55f && std::fabs(b)>std::fabs(a)+0.20f) return b>0?2:0;
      if(std::fabs(a)>0.55f && std::fabs(a)>std::fabs(b)+0.20f) return a>0?1:3;
      return -1;
    };
    // This panel's native view is opposite the sensor's positive Y direction.
    // X has the opposite screen handedness: positive X selects 90 degrees.
    int next=direction(filteredX,filteredY);
    if(buttonDown || norm<0.75f || norm>1.25f || spin>80.f || next<0 || direction(x,y)!=next) {
      cancelPending(); return false;
    }
    if(next==rotation) { cancelPending(); return false; }
    if(!pending || candidate!=next) { candidate=next; candidateAt=now; pending=true; }
    if(uint32_t(now-candidateAt)<350) return false;
    rotation=candidate; pending=false; return true;
  }
};

// Outer buttons act as previous/next: whichever is on the left, or on top, goes back.
// With the buttons below the picture (rotation 2) they are already in order.
// Middle select/back is invariant in every orientation.
inline bool outerSwapped(uint8_t rotation) { return (rotation&3)==0 || (rotation&3)==3; }
inline int navigationButton(int physical,uint8_t rotation) {
  return outerSwapped(rotation) && physical!=1 ? 2-physical : physical;
}
// Inverse mapping from a transmitted display pixel to the logical framebuffer.
inline int displayPixelIndex(int outputIndex,uint8_t rotation) {
  int x=outputIndex%128, y=outputIndex/128;
  switch(rotation&3) {
    case 1: return (127-x)*128+y;
    case 2: return 128*128-1-outputIndex;
    case 3: return x*128+127-y;
    default: return outputIndex;
  }
}
