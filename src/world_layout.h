#pragma once
#include <cmath>
#include <algorithm>
struct WorldPoint { float x,y; };
// Preserve the selected character's silhouette while neighbors keep their direction.
inline WorldPoint worldClearance(WorldPoint p,WorldPoint focus,float radius,unsigned seed){
 float dx=p.x-focus.x,dy=p.y-focus.y,d=std::hypot(dx,dy);
 if(d>=radius)return p;
 if(d<1){float angle=(seed%628)*.01f;dx=std::cos(angle);dy=std::sin(angle);d=1;}
 return {focus.x+dx/d*radius,focus.y+dy/d*radius};
}
inline WorldPoint worldEdgeMarker(WorldPoint p){
 float dx=p.x-64,dy=p.y-60,s=std::min(58.f/std::max(1.f,std::fabs(dx)),40.f/std::max(1.f,std::fabs(dy)));
 return {64+dx*s,60+dy*s};
}
