#pragma once
#include <array>
#include <algorithm>
#include <cmath>
namespace wuwa::hover {
struct Point { float x=0,y=0; };
using Quad=std::array<Point,4>;
inline bool Valid(const Quad& quad,float width,float height) {
  if(width<=0 || height<=0)return false;
  float area=0,minx=quad[0].x,maxx=minx,miny=quad[0].y,maxy=miny;
  for(size_t i=0;i<4;++i) {
    const auto& a=quad[i];const auto& b=quad[(i+1)%4];
    if(!std::isfinite(a.x) || !std::isfinite(a.y) || (a.x==-1 && a.y==-1) || std::abs(a.x)>width*4 || std::abs(a.y)>height*4)return false;
    area+=a.x*b.y-a.y*b.x;
    minx=std::min(minx,a.x);maxx=std::max(maxx,a.x);miny=std::min(miny,a.y);maxy=std::max(maxy,a.y);
  }
  return std::abs(area)>2 && maxx>=0 && maxy>=0 && minx<=width && miny<=height;
}
inline bool Contains(const Quad& quad,const Point& point) {
  if(!std::isfinite(point.x) || !std::isfinite(point.y))return false;
  bool positive=false,negative=false;
  for(size_t i=0;i<4;++i) {
    const auto& a=quad[i];const auto& b=quad[(i+1)%4];
    const float cross=(b.x-a.x)*(point.y-a.y)-(b.y-a.y)*(point.x-a.x);
    positive|=cross>0.01f;negative|=cross<-.01f;
  }
  return !(positive && negative);
}
}
