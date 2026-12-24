#pragma once
// Offline meshoptimizer-generated variants. Original triangle corner IDs are
// kept on disk to avoid duplicating vertex attributes; prototype expands them
// to the demo's Tri representation at startup.
struct OpaqueLod {
  struct Level {uint32_t faces;float error;std::vector<Cluster> groups;};
  struct Object {Cluster bounds;V center;float r2,r;std::vector<Level> levels;};
  std::vector<Object> objects;
  float pixelsPerTriangle=16, errorPx=.8f;bool sphere=false,enabled=true;
  size_t originalFaces=0,storedVariants=0;
  explicit OpaqueLod(Assets& a,const WaterLod& water,const char* file) {
    auto t=Clock::now();
    if(auto s=std::getenv("AK_OPAQUE_TARGET"))pixelsPerTriangle=std::clamp(float(std::atof(s)),1.f,10000.f);
    if(auto s=std::getenv("AK_OPAQUE_ERROR"))errorPx=std::clamp(float(std::atof(s)),0.f,10.f);
    if(auto s=std::getenv("AK_OPAQUE_SPHERE"))sphere=std::atoi(s)!=0;
    std::ifstream f(file,std::ios::binary);char sig[8];uint32_t hdr[3];readN(f,sig,8);readN(f,hdr,3);
    require(!std::memcmp(sig,"AKOPLOD1",8)&&hdr[0]==water.sourceWater+water.sourceOpaque&&hdr[1]==water.sourceOpaque&&hdr[2]>0&&hdr[2]<100000,"opaque LOD source mismatch");
    originalFaces=hdr[1];uint32_t expected=0;size_t before=a.tris.size();
    try {
      for(uint32_t o=0;o<hdr[2];o++) {
        uint32_t v[3];readN(f,v,3);auto start=v[0],count=v[1],lv=v[2];
        require(start==expected&&count>0&&size_t(start)+count<=originalFaces&&lv<=5,"invalid object LOD header");
        expected+=count;Object obj;obj.bounds=WaterLod::bound(start,count);
        for(size_t j=start;j<size_t(start)+count;j++)for(auto p:a.tris[j].v)WaterLod::expand(obj.bounds,p.p);
        obj.center=mul3(add3(obj.bounds.lo,obj.bounds.hi),.5f);auto rad=mul3(sub3(obj.bounds.hi,obj.bounds.lo),.5f);obj.r2=dot3(rad,rad);obj.r=std::sqrt(obj.r2);
        obj.levels.push_back({count,0,WaterLod::makeGroups(a.tris,start,start+count)});
        for(uint32_t k=0;k<lv;k++){
          uint32_t n;float error;readN(f,&n,1);readN(f,&error,1);
          require(n>0&&n<obj.levels.back().faces&&std::isfinite(error)&&error>=obj.levels.back().error,"invalid LOD error/count");
          std::vector<uint32_t> ix(size_t(n)*3);readN(f,ix.data(),ix.size());
          size_t first=a.tris.size();
          for(size_t i=0;i<ix.size();i+=3){
            d::Tri tri{};require(ix[i]<size_t(count)*3,"bad LOD vertex index");tri.m=a.tris[start+ix[i]/3].m;
            for(int j=0;j<3;j++){
              auto idx=ix[i+j];require(idx<size_t(count)*3&&a.tris[start+idx/3].m==tri.m,"LOD attribute material boundary mismatch");
              tri.v[j]=a.tris[start+idx/3].v[idx%3];
            }
            a.tris.push_back(tri);
          }
          obj.levels.push_back({n,error,WaterLod::makeGroups(a.tris,first,a.tris.size())});
          storedVariants+=n;
        }
        objects.push_back(std::move(obj));
      }
      require(expected==originalFaces&&f.peek()==EOF,"opaque LOD size mismatch");
    } catch(...) {a.tris.resize(before);throw;}
    std::cerr<<"OPAQUE_BUILD objects="<<objects.size()<<" original="<<originalFaces<<" variants="<<storedVariants<<" seconds="<<sec(t)<<" pxPerTri="<<pixelsPerTriangle<<" errorPx="<<errorPx<<"\n";
  }
  std::vector<Cluster> choose(const Lens& l,int w,int h,bool reflection)const{
    auto t=Clock::now();std::vector<Cluster> groups;
    size_t orig=0,selected=0,nvis=0,denUnsat=0,errUnsat=0;
    std::array<size_t,6> levelCount{};
    float maxErr=0;
    const float focal=.5f*w*l.sx;
    for(const auto& ob:objects){
      if(!inside(l,ob.bounds))continue;nvis++;orig+=ob.levels[0].faces;
      float centerZ=dot3(sub3(ob.center,l.eye),l.f);
      float minX=1.e20f,minY=1.e20f,maxX=-1.e20f,maxY=-1.e20f,minZ=1.e20f;bool near=false;
      if(sphere){minZ=centerZ-ob.r;near=minZ<=l.nearZ;}
      else for(int k=0;k<8;k++){
        V p{(k&1)?ob.bounds.hi.x:ob.bounds.lo.x,(k&2)?ob.bounds.hi.y:ob.bounds.lo.y,(k&4)?ob.bounds.hi.z:ob.bounds.lo.z};
        auto q=l.project(p);minZ=std::min(minZ,q.w);
        if(q.w<=l.nearZ){near=true;continue;}
        float x=q.x/q.w,y=q.y/q.w;minX=std::min(minX,x);maxX=std::max(maxX,x);minY=std::min(minY,y);maxY=std::max(maxY,y);
      }
      float area=near?float(w)*h:std::max(0.f,std::min(1.f,maxX)-std::max(-1.f,minX))*w*.5f*
                       std::max(0.f,std::min(1.f,maxY)-std::max(-1.f,minY))*h*.5f;
      // Sphere approximation: compare count*P*Z² to pi*f²*R², no per-object division.
      float den=pixelsPerTriangle*centerZ*centerZ;
      float numerator=std::min(float(w)*h*centerZ*centerZ,ak::pi*focal*focal*ob.r2);
      size_t budget=std::max(size_t(1),size_t(std::ceil(area/pixelsPerTriangle)));
      auto fits=[&](uint32_t faces){return sphere?faces==1||float(faces-1)*den<numerator:faces<=budget;};
      auto estimate=[&](const Level& x){
        if(x.error==0)return 0.f;
        if(minZ-x.error<=l.nearZ)return std::numeric_limits<float>::infinity();
        // Meshoptimizer appearance-error estimate, not strict Hausdorff.
        return focal*x.error*(1+std::max(1/l.sx,1/l.sy))/(minZ-x.error);
      };
      size_t best=0;
      if(!near && !fits(ob.levels[0].faces)){
        for(size_t i=1;i<ob.levels.size();i++){
          if(errorPx>0&&estimate(ob.levels[i])>errorPx){errUnsat++;break;}
          best=i;if(fits(ob.levels[i].faces))break;
        }
      }
      const auto& v=ob.levels[best];maxErr=std::max(maxErr,estimate(v));selected+=v.faces;
      if(!fits(v.faces))denUnsat++;levelCount[best]++;
      groups.insert(groups.end(),v.groups.begin(),v.groups.end());
    }
    std::cerr<<"OPAQUE_SELECT pass="<<(reflection?"reflection":"main")<<" measure="<<(sphere?"sphere":"aabb")<<" visible="<<nvis<<" original="<<orig<<" selected="<<selected
      <<" densityUnsatisfied="<<denUnsat<<" errorLimited="<<errUnsat<<" maxEstimatedPx="<<maxErr<<" ms="<<1000*sec(t);
    for(size_t i=0;i<levelCount.size();i++)std::cerr<<" L"<<i<<"="<<levelCount[i];
    std::cerr<<"\n";return groups;
  }
};
