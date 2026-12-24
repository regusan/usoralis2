#pragma once
// Camera-adaptive water mesh. Original Cartesian grid only; no assumptions
// about the scene's water material ID or grid dimensions.
struct WaterLod {
  static constexpr int PatchCells=16;
  struct Level {
    int step=1; float maxHeightError=0, maxNormalError=0;
    uint32_t faces=0;
    std::vector<Cluster> groups;
  };
  struct Patch {
    Cluster bounds;
    std::vector<Level> levels;
    int previous=-1;
  };
  struct GridIndex {int x,y;};
  std::vector<Patch> patches;
  std::vector<Cluster> opaqueGroups;
  size_t sourceWater=0,sourceOpaque=0,variantWater=0;
  int nx=0,ny=0;
  float pixelError=0.25f,normalError=.035f;
  bool originalPatches=false;

  static void expand(Cluster& c,V p) {
    c.lo={std::min(c.lo.x,p.x),std::min(c.lo.y,p.y),std::min(c.lo.z,p.z)};
    c.hi={std::max(c.hi.x,p.x),std::max(c.hi.y,p.y),std::max(c.hi.z,p.z)};
  }
  static Cluster bound(uint32_t start,uint32_t count) {
    return {start,count,{1.e30f,1.e30f,1.e30f},{-1.e30f,-1.e30f,-1.e30f}};
  }
  static std::vector<Cluster> makeGroups(const std::vector<d::Tri>& tris,size_t first,size_t end) {
    std::vector<Cluster> out;
    for(size_t k=first;k<end;k+=GROUP) {
      auto c=bound(uint32_t(k),uint32_t(std::min(size_t(GROUP),end-k)));
      for(uint32_t i=0;i<c.count;i++)for(auto& v:tris[k+i].v)expand(c,v.p);
      out.push_back(c);
    }
    return out;
  }

  // Exact piecewise-linear overlay error up to double rounding. The
  // difference of the two affine fields is affine on every overlapping
  // pair of fine/coarse triangles, so its extrema occur on the polygon
  // vertices where they intersect. Norm of the normal difference is convex.
  static void errorBound(const std::vector<d::Vertex>& grid,int stride,
      GridIndex a,GridIndex b,GridIndex c,Level& l) {
    auto get=[&](GridIndex i)->const d::Vertex&{return grid[size_t(i.y)*stride+i.x];};
    const auto &v0=get(a),&v1=get(b),&v2=get(c);
    const double ax=double(v1.p.x)-v0.p.x,ay=double(v1.p.y)-v0.p.y;
    const double bx=double(v2.p.x)-v0.p.x,by=double(v2.p.y)-v0.p.y;
    const double d=ax*by-ay*bx;
    require(d>0,"water LOD degenerate or inverted triangle");
    const int minx=std::min({a.x,b.x,c.x}),maxx=std::max({a.x,b.x,c.x});
    const int miny=std::min({a.y,b.y,c.y}),maxy=std::max({a.y,b.y,c.y});
    struct E {double x,y,z,nx,ny,nz;};
    auto eval=[&](GridIndex i){
      auto& v=get(i);
      double vx=double(v.p.x)-v0.p.x,vy=double(v.p.y)-v0.p.y;
      double u=(vx*by-vy*bx)/d,w=(ax*vy-ay*vx)/d;
      return E{v.p.x,v.p.y,
        v0.p.z+u*(double(v1.p.z)-v0.p.z)+w*(double(v2.p.z)-v0.p.z)-v.p.z,
        v0.n.x+u*(double(v1.n.x)-v0.n.x)+w*(double(v2.n.x)-v0.n.x)-v.n.x,
        v0.n.y+u*(double(v1.n.y)-v0.n.y)+w*(double(v2.n.y)-v0.n.y)-v.n.y,
        v0.n.z+u*(double(v1.n.z)-v0.n.z)+w*(double(v2.n.z)-v0.n.z)-v.n.z};
    };
    const d::Vertex corners[]={v0,v1,v2};
    auto edge=[&](int i,E p){
      const auto& u=corners[i].p;const auto& v=corners[(i+1)%3].p;
      return (double(v.x)-u.x)*(p.y-u.y)-(double(v.y)-u.y)*(p.x-u.x);
    };
    auto mixE=[](E a,E b,double t){return E{
      a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t,a.z+(b.z-a.z)*t,
      a.nx+(b.nx-a.nx)*t,a.ny+(b.ny-a.ny)*t,a.nz+(b.nz-a.nz)*t};};
    double maxZ=0,maxN2=0;
    auto clipFine=[&](E a,E b,E c) {
      E ring[2][8]={{a,b,c},{}};int used=3,side=0;
      for(int k=0;k<3&&used;k++) {
        int n=0;auto prev=ring[side][used-1];double f0=edge(k,prev);
        for(int j=0;j<used;j++){
          auto cur=ring[side][j];double f1=edge(k,cur);
          if((f0<0)!=(f1<0))ring[1-side][n++]=mixE(prev,cur,f0/(f0-f1));
          if(f1>=0)ring[1-side][n++]=cur;
          prev=cur;f0=f1;
        }
        used=n;side=1-side;
      }
      for(int i=0;i<used;i++){
        auto q=ring[side][i];
        maxZ=std::max(maxZ,std::abs(q.z));maxN2=std::max(maxN2,q.nx*q.nx+q.ny*q.ny+q.nz*q.nz);
      }
    };
    // First cheap affine extrapolation bound. Flat patches can skip the
    // more expensive overlay without sacrificing correctness.
    double quickZ=0,quickN2=0;
    for(int y=miny;y<=maxy;y++)for(int x=minx;x<=maxx;x++){
      auto q=eval({x,y});quickZ=std::max(quickZ,std::abs(q.z));quickN2=std::max(quickN2,q.nx*q.nx+q.ny*q.ny+q.nz*q.nz);
    }
    if(quickZ<1.e-7 && quickN2<1.e-12) {maxZ=quickZ;maxN2=quickN2;}
    else for(int y=miny;y<maxy;y++)for(int x=minx;x<maxx;x++){
      auto a=eval({x,y}),b=eval({x+1,y}),c=eval({x+1,y+1}),d=eval({x,y+1});
      clipFine(a,b,c);clipFine(a,c,d);
    }
    // non-zero numerical guard; exact planar patches retain zero error.
    if(maxZ>0)maxZ+=1.e-8;
    if(maxN2>0)maxN2+=1.e-14;
    l.maxHeightError=std::max(l.maxHeightError,float(maxZ));
    l.maxNormalError=std::max(l.maxNormalError,float(std::sqrt(maxN2)));
  }

  WaterLod(Assets& a) {
    auto start=Clock::now();
    if(const char* s=std::getenv("AK_LOD_ERROR"))pixelError=std::clamp(float(std::atof(s)),.02f,2.f);
    if(const char* s=std::getenv("AK_LOD_NORMAL"))normalError=std::clamp(float(std::atof(s)),.005f,.4f);
    if(const char* s=std::getenv("AK_LOD"))originalPatches=std::string_view(s)=="patches";
    size_t first=a.tris.size(),end=0;
    for(size_t i=0;i<a.tris.size();i++)if(a.mats[a.tris[i].m].flags&1u){first=std::min(first,i);end=i+1;}
    require(first<end && (end-first)%2==0,"water LOD requires one rectangular triangle grid");
    uint32_t mat=a.tris[first].m;
    for(size_t i=first;i<end;i++)require(a.tris[i].m==mat,"water triangle run is not contiguous");
    const size_t cells=(end-first)/2;
    const float firstY=a.tris[first].v[0].p.y;
    while(size_t(nx)<cells && a.tris[first+2*nx].v[0].p.y==firstY)nx++;
    require(nx>1 && cells%nx==0,"water grid width is invalid");
    ny=int(cells/nx);
    require(ny>1,"water grid height is invalid");
    sourceWater=end-first;sourceOpaque=a.tris.size()-sourceWater;
    const int stride=nx+1;
    std::vector<d::Vertex> grid(size_t(stride)*(ny+1));
    std::vector<uint8_t> assigned(grid.size());
    auto install=[&](int x,int y,const d::Vertex& v) {
      size_t i=size_t(y)*stride+x;
      if(assigned[i])require(std::memcmp(&grid[i],&v,sizeof(v))==0,"water grid seam or discontinuous vertex attribute");
      else {grid[i]=v;assigned[i]=1;}
    };
    for(int y=0;y<ny;y++)for(int x=0;x<nx;x++){
      size_t i=first+2*(size_t(y)*nx+x);
      const auto &t0=a.tris[i],&t1=a.tris[i+1];
      require(t0.v[0].p.x<t0.v[1].p.x && t0.v[0].p.y==t0.v[1].p.y &&
              t0.v[1].p.x==t0.v[2].p.x && t0.v[1].p.y<t0.v[2].p.y,
              "water triangle does not have expected grid topology");
      install(x,y,t0.v[0]);install(x+1,y,t0.v[1]);install(x+1,y+1,t0.v[2]);
      install(x,y,t1.v[0]);install(x+1,y+1,t1.v[1]);install(x,y+1,t1.v[2]);
    }
    for(int y=0;y<=ny;y++)for(int x=0;x<=nx;x++){
      auto& v=grid[size_t(y)*stride+x];
      require(v.p.x==grid[x].p.x && v.p.y==grid[size_t(y)*stride].p.y,"water grid is not Cartesian");
    }
    std::vector<d::Tri> out;
    out.reserve(a.tris.size()+sourceWater/2);
    out.insert(out.end(),a.tris.begin(),a.tris.begin()+first);
    out.insert(out.end(),a.tris.begin()+end,a.tris.end());
    opaqueGroups=makeGroups(out,0,out.size());
    auto point=[&](GridIndex q)->const d::Vertex&{return grid[size_t(q.y)*stride+q.x];};
    for(int py=0;py<ny;py+=PatchCells)for(int px=0;px<nx;px+=PatchCells){
      int ux=std::min(nx,px+PatchCells),uy=std::min(ny,py+PatchCells);
      Patch patch;
      patch.bounds=bound(0,0);
      for(int y=py;y<=uy;y++)for(int x=px;x<=ux;x++)expand(patch.bounds,point({x,y}).p);
      for(int step=1;step<=PatchCells;step*=2){
        if((ux-px)%step || (uy-py)%step)break;
        if(originalPatches && step>1)break;
        Level l;l.step=step;
        size_t levelFirst=out.size();
        auto tri=[&](GridIndex q,GridIndex r,GridIndex s) {
          out.push_back({mat,{point(q),point(r),point(s)}});
          errorBound(grid,stride,q,r,s,l);
        };
        for(int y=py;y<uy;y+=step)for(int x=px;x<ux;x+=step) {
          if(step==1){
            size_t i=first+2*(size_t(y)*nx+x);
            out.push_back(a.tris[i]);out.push_back(a.tris[i+1]);continue;
          }
          int x1=x+step,y1=y+step;
          if(x>px&&x1<ux&&y>py&&y1<uy){
            tri({x,y},{x1,y},{x1,y1});tri({x,y},{x1,y1},{x,y1});continue;
          }
          // Boundary cells have a center at an original grid vertex. The fan
          // retains every fine vertex on the patch's outer boundary; edges
          // in the patch interior have only their coarse endpoints. Thus
          // neighbors at arbitrary LOD share identical piecewise-linear edges.
          GridIndex center{x+step/2,y+step/2};
          std::vector<GridIndex> perimeter;
          int strideB=(y==py)?1:step,strideR=(x1==ux)?1:step,
              strideT=(y1==uy)?1:step,strideL=(x==px)?1:step;
          for(int k=x;k<x1;k+=strideB)perimeter.push_back({k,y});
          for(int k=y;k<y1;k+=strideR)perimeter.push_back({x1,k});
          for(int k=x1;k>x;k-=strideT)perimeter.push_back({k,y1});
          for(int k=y1;k>y;k-=strideL)perimeter.push_back({x,k});
          for(size_t k=0;k<perimeter.size();k++)tri(center,perimeter[k],perimeter[(k+1)%perimeter.size()]);
        }
        l.faces=uint32_t(out.size()-levelFirst);
        l.groups=makeGroups(out,levelFirst,out.size());
        patch.levels.push_back(std::move(l));
      }
      require(!patch.levels.empty(),"no full-resolution patch variant");
      patches.push_back(std::move(patch));
    }
    variantWater=out.size()-sourceOpaque;
    // Move only after successful full validation; preserve original if any
    // prerequisite fails. Original shadow maps are created before this move.
    a.tris=std::move(out);
    std::cerr << "LOD_BUILD grid="<<nx<<"x"<<ny<<" patches="<<patches.size()
              <<" sourceWater="<<sourceWater<<" sourceOpaque="<<sourceOpaque
              <<" storedWaterVariants="<<variantWater<<" seconds="<<sec(start)
              <<" pixelError="<<pixelError<<" normalError="<<normalError<<"\n";
  }

  std::vector<Cluster> choose(const Lens& l,int w,int h) {
    auto start=Clock::now();
    std::vector<Cluster> g=opaqueGroups;
    std::array<size_t,6> selected{},faceCount{};
    size_t visibleFullFaces=0,totalVisible=0,visible=0;
    float maxSelectedError=0,maxSelectedNormal=0;
    std::vector<float> oneErr,oneN;
    const float focal=.5f*w*l.sx;
    for(auto& p:patches) {
      if(!inside(l,p.bounds))continue;
      visible++;
      visibleFullFaces+=p.levels[0].faces;
      const V c=sub3(mul3(add3(p.bounds.lo,p.bounds.hi),.5f),l.eye);
      const V r=mul3(sub3(p.bounds.hi,p.bounds.lo),.5f);
      const float minZ=dot3(c,l.f)-std::abs(l.f.x)*r.x-std::abs(l.f.y)*r.y-std::abs(l.f.z)*r.z;
      // Perspective projection of a vertical displacement. Bound ratios by
      // the screen frustum (visible points) and a safety factor for its edge.
      const float factor=std::max(std::abs(l.r.z)+std::abs(l.f.z)/l.sx,
                                  std::abs(l.up.z)+std::abs(l.f.z)/l.sy)*1.05f;
      auto error=[&](const Level& v) {
        if(v.maxHeightError==0)return 0.f;
        float den=minZ-v.maxHeightError*std::abs(l.f.z);
        if(den<=l.nearZ)return std::numeric_limits<float>::infinity();
        return focal*v.maxHeightError*factor/den;
      };
      auto ok=[&](int i,float hysteresis) {
        auto& v=p.levels[i];
        return error(v)<=pixelError*hysteresis && v.maxNormalError<=normalError*hysteresis;
      };
      if(p.levels.size()>1){oneErr.push_back(error(p.levels[1]));oneN.push_back(p.levels[1].maxNormalError);}
      int best=0;
      for(int i=int(p.levels.size())-1;i>0;i--)if(ok(i,1.f)){best=i;break;}
      if(p.previous>=0 && p.previous<best && ok(p.previous,1.f)) {
        // Coarsen only with margin. Refine immediately if the selected level
        // exceeds the target. Shared original boundaries prevent cracks.
        while(best>p.previous&&!ok(best,.7f))best--;
      }
      p.previous=best;
      auto& v=p.levels[best];
      selected[best]++;faceCount[best]+=v.faces;totalVisible+=v.faces;
      maxSelectedError=std::max(maxSelectedError,error(v));
      maxSelectedNormal=std::max(maxSelectedNormal,v.maxNormalError);
      g.insert(g.end(),v.groups.begin(),v.groups.end());
    }
    std::cerr << "LOD_SELECT visiblePatches="<<visible<<" visibleOriginalWater="<<visibleFullFaces
      <<" selectedWater="<<totalVisible<<" opaque="<<sourceOpaque<<" groups="<<g.size()
      <<" ms="<<1000*sec(start)<<" projectedBoundPx="<<maxSelectedError
      <<" normalBound="<<maxSelectedNormal;
    for(int i=0;i<6;i++)std::cerr<<" L"<<i<<"="<<selected[i]<<":"<<faceCount[i];
    if(!oneErr.empty()){std::sort(oneErr.begin(),oneErr.end());std::sort(oneN.begin(),oneN.end());std::cerr<<" step2Px_min/median/max="<<oneErr.front()<<","<<oneErr[oneErr.size()/2]<<","<<oneErr.back()<<" step2N_min/median/max="<<oneN.front()<<","<<oneN[oneN.size()/2]<<","<<oneN.back();}
    std::cerr<<"\n";
    return g;
  }
};
