#include "../src/orientation_policy.h"
#include <cassert>
#include <limits>
#include <cstdio>

static void settle(FourWayOrientation& o,float x,float y,float z,uint32_t start=0,bool held=false,float spin=0) {
  for(uint32_t dt=0;dt<=1200;dt+=40) o.update(x,y,z,spin,0,0,start+dt,held);
}
int main() {
  FourWayOrientation o;
  settle(o,0,1,0); assert(o.rotation==2); // correct the reported upside-down Y mapping
  settle(o,1,0,0,2000); assert(o.rotation==1);
  settle(o,0,-1,0,4000); assert(o.rotation==0);
  settle(o,-1,0,0,6000); assert(o.rotation==3);
  settle(o,0,0,1,8000); assert(o.rotation==3); // flat holds
  settle(o,0,1,0,10000,true); assert(o.rotation==3);
  settle(o,0,1,0,12000,false,100); assert(o.rotation==3);
  settle(o,0,2,0,14000); assert(o.rotation==3);
  settle(o,.7f,.7f,0,16000); assert(o.rotation==3);
  settle(o,0,1,0,18000); assert(o.rotation==2);

  FourWayOrientation dwell;
  for(uint32_t t=0;t<=320;t+=40) assert(!dwell.update(0,1,0,0,0,0,t,false));
  assert(dwell.update(0,1,0,0,0,0,360,false)); assert(dwell.rotation==2);

  FourWayOrientation interrupted;
  for(uint32_t t=0;t<=280;t+=40) interrupted.update(0,1,0,0,0,0,t,false);
  interrupted.cancelPending();
  assert(!interrupted.update(0,1,0,0,0,0,400,false));
  assert(!interrupted.update(0,1,0,0,0,0,720,false));
  assert(interrupted.update(0,1,0,0,0,0,760,false));

  FourWayOrientation pressed;
  settle(pressed,0,1,0,0,true); assert(pressed.rotation==0);
  assert(!pressed.update(0,1,0,0,0,0,1240,false));
  assert(!pressed.update(0,1,0,0,0,0,1560,false));
  assert(pressed.update(0,1,0,0,0,0,1600,false));

  FourWayOrientation invalid;
  invalid.update(0,1,0,0,0,0,0,false);
  assert(!invalid.update(0,std::numeric_limits<float>::quiet_NaN(),0,0,0,0,400,false));
  assert(!invalid.update(0,1,0,0,0,0,440,false)); assert(invalid.rotation==0);

  FourWayOrientation wrap;
  settle(wrap,0,1,0,UINT32_MAX-200); assert(wrap.rotation==2);

  for(uint8_t r=0;r<4;r++) {
    assert(navigationButton(1,r)==1);
    bool swapped=r==0 || r==3; // buttons above the picture, or to its right with the first one at the bottom
    assert(navigationButton(0,r)==(swapped?2:0));
    assert(navigationButton(2,r)==(swapped?0:2));
    // Opposite orientations must always exchange the outer buttons.
    assert(navigationButton(0,r)!=navigationButton(0,(r+2)%4));
    bool visited[128*128]={};
    for(int i=0;i<128*128;i++) {
      int p=displayPixelIndex(i,r);
      assert(p>=0 && p<128*128 && !visited[p]); visited[p]=true;
      assert(displayPixelIndex(p,(4-r)%4)==i);
    }
  }
  // Independent corner and off-diagonal pixel checks for the quarter turns.
  assert(displayPixelIndex(0,1)==16256);
  assert(displayPixelIndex(127,1)==0);
  assert(displayPixelIndex(128,1)==16257);
  assert(displayPixelIndex(0,2)==16383);
  assert(displayPixelIndex(0,3)==127);
  assert(displayPixelIndex(127,3)==16383);
  assert(displayPixelIndex(128,3)==126);
  std::puts("Four-direction poses, corrected baseline, motion rejection, buttons, and pixel transforms passed");
}
