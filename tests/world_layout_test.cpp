#include "../src/world_layout.h"
#include <cassert>
int main(){
 for(unsigned id=0;id<100;id++)for(int x=-200;x<200;x+=7)for(int y=-200;y<200;y+=7){
  WorldPoint p={float(x),float(y)},focus={64,65};float radius=48;
  auto q=worldClearance(p,focus,radius,id);assert(std::isfinite(q.x)&&std::isfinite(q.y));assert(std::hypot(q.x-focus.x,q.y-focus.y)>=radius-.001f);
  if(std::hypot(p.x-focus.x,p.y-focus.y)>=radius)assert(q.x==p.x&&q.y==p.y);
  if(x<0||x>128||y<15||y>103){auto e=worldEdgeMarker(p);assert(e.x>=5.99&&e.x<=122.01&&e.y>=19.99&&e.y<=100.01);}
 }
 for(unsigned id=0;id<100;id++){auto q=worldClearance({64,65},{64,65},48,id);assert(std::hypot(q.x-64,q.y-65)>47.99);}
}
