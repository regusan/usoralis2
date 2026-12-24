#pragma once
// Same 4-bit subpixel/top-left coverage convention as us2's Scanline2,
// with 64-bit edge coefficients. Necessary for full-frame coordinates >1024.
// No tile remapping; all workers address a single shared framebuffer.
namespace fullcov {
using I=int64_t;
struct Point{I x,y;};
struct Edge{I a,b,c;};
inline I floorDiv(I n,I d){I q=n/d,r=n%d;return q-(r<0);}
inline I ceilDiv(I n,I d){return -floorDiv(-n,d);}
inline I cross(Point a,Point b,Point p){return (b.x-a.x)*(p.y-a.y)-(b.y-a.y)*(p.x-a.x);}
struct Walker {
 I q=0,r=0,d=1,dq=0,dr=0;
 void init(I n,I step,I div){d=div;q=floorDiv(n,d);r=n-q*d;dq=floorDiv(step,d);dr=step-dq*d;}
 void advance(){q+=dq;r+=dr;if(r>=d){r-=d;++q;}}
 I lower() const{return q+(r!=0);}
 I upper() const{return q;}
};
// Conservative pixel-center box, expanded by one subpixel to guard
// projection-rounding differences. Identical 4-bit rounding to spans.
inline u::RasterBounds conservativePixelBounds(const std::array<u::Vec2,3>& screen,u::RasterBounds bounds) {
  I lx=INT64_MAX,ly=INT64_MAX,hx=INT64_MIN,hy=INT64_MIN;
  for(auto p:screen){
    if(!std::isfinite(p.x)||!std::isfinite(p.y)||std::abs(p.x)>1000000||std::abs(p.y)>1000000)return bounds;
    auto fx=[](float f){return I(f*16+(f>=0?.5f:-.5f));};
    I x=fx(p.x),y=fx(p.y);lx=std::min(lx,x);ly=std::min(ly,y);hx=std::max(hx,x);hy=std::max(hy,y);
  }
  return {.x0=int(std::max<I>(bounds.x0,ceilDiv(lx-1-8,16))),
          .x1=int(std::min<I>(bounds.x1,floorDiv(hx+1-8,16)+1)),
          .y0=int(std::max<I>(bounds.y0,ceilDiv(ly-1-8,16))),
          .y1=int(std::min<I>(bounds.y1,floorDiv(hy+1-8,16)+1))};
}
template<class F>
void spans(const std::array<u::Vec2,3>& screen,u::RasterBounds bounds,F span){
 constexpr I Subpixel=16;
 std::array<Point,3> p;
 for(int i=0;i<3;i++){
   auto v=screen[i];
   if(!std::isfinite(v.x)||!std::isfinite(v.y)||std::abs(v.x)>1000000||std::abs(v.y)>1000000)return;
   auto fx=[](float f){return I(f*Subpixel+(f>=0?.5f:-.5f));};
   p[i]={fx(v.x),fx(v.y)};
 }
 I area=cross(p[0],p[1],p[2]);if(!area)return;
 if(area<0)std::swap(p[1],p[2]);
 I loX=std::min({p[0].x,p[1].x,p[2].x}),hiX=std::max({p[0].x,p[1].x,p[2].x});
 I lo=std::min({p[0].y,p[1].y,p[2].y}),hi=std::max({p[0].y,p[1].y,p[2].y});
 I mid=p[0].y+p[1].y+p[2].y-lo-hi;
 I xMin=std::max<I>(bounds.x0,ceilDiv(loX-8,16)),xMax=std::min<I>(bounds.x1,floorDiv(hiX-8,16)+1);
 I yMin=std::max<I>(bounds.y0,ceilDiv(lo-8,16)),yMax=std::min<I>(bounds.y1,floorDiv(hi-8,16)+1);
 if(xMin>=xMax||yMin>=yMax)return;
 std::array<Edge,3> e;
 for(int i=0;i<3;i++){
   Point a=p[i],b=p[(i+1)%3];I dx=b.x-a.x,dy=b.y-a.y;
   bool inclusive=dy<0||(dy==0&&dx>0);
   e[i]={-dy*Subpixel,dx*Subpixel,cross(a,b,{8,8})-(inclusive?0:1)};
 }
 auto half=[&](I y0,I y1){
   I begin=std::max(yMin,ceilDiv(y0-8,16)),end=std::min(yMax,ceilDiv(y1-8,16));
   if(begin>=end)return;
   int li=-1,ri=-1;
   for(int i=0;i<3;i++){
      I a=p[i].y,b=p[(i+1)%3].y;
      if(std::min(a,b)>y0||std::max(a,b)<y1)continue;
      if(e[i].a>0)li=i;else if(e[i].a<0)ri=i;
   }
   if(li<0||ri<0)return;
   auto L=e[li],R=e[ri];Walker left,right;
   left.init(-(L.b*begin+L.c),-L.b,L.a);
   right.init(R.b*begin+R.c,R.b,-R.a);
   for(I y=begin;y<end;y++){
     I x0=std::max(xMin,left.lower()),x1=std::min(xMax,right.upper()+1);
     if(x0<x1)span(int(y),int(x0),int(x1));
     left.advance();right.advance();
   }
 };
 if(lo<mid)half(lo,mid);if(mid<hi)half(mid,hi);
}
}
