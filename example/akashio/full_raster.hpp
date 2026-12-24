#pragma once
#include "ProjectionSimd.hpp"
// Full buffer path: project and clip once globally, then partition work by
// non-overlapping scan rows. The pixel/depth buffers are never tiled.
struct ProjectedTri{
  CutVert v[3];
  uint32_t id;
};
double rasterFull(const Assets& a,const std::vector<Cluster>& groups,const Lens& lens,
                  int w,int h,std::vector<VisPixel>& vis,bool reflectionPass=false,projection::Kernel projectKernel=nullptr){
  auto start=Clock::now();
  const bool earlyCull=gEarlyPixelBoxCull;
  constexpr int Batch=3072;
  unsigned workers=std::clamp(std::thread::hardware_concurrency(),1u,9u);
  workers=std::min(workers,unsigned(h));
  struct ProjectedGroup {std::vector<ProjectedTri> tris; std::array<std::vector<uint32_t>,9> stripes;};
  std::vector<ProjectedGroup> projected(groups.size());
  auto stripe=[&](int y){return unsigned((size_t(y+1)*workers-1)/h);};
  std::vector<size_t> visited(groups.size()),transformed(groups.size());
  std::atomic<size_t> next{0};
  std::vector<std::thread> threads;
#ifdef AK_COUNTERS
  std::vector<RasterCounters> stats(workers);
#endif
  for(unsigned k=0;k<workers;k++)threads.emplace_back([&,k]{
    size_t i;
    while((i=next.fetch_add(1))<groups.size()){
      const auto& g=groups[i];if(!inside(lens,g))continue;
      visited[i]=g.count;
      auto& group=projected[i];auto& out=group.tris;out.reserve(g.count);
      projection::ClipBlock clip;
      bool packed=false;
      for(uint32_t j=g.start;j<g.start+g.count;j++){
        const unsigned lane=(j-g.start)%16;
        if(lane==0){
          packed=projectKernel && g.start+g.count-j>=16;
          if(packed && reflectionPass){
            for(unsigned b=0;b<16;++b){
              const auto& t=a.tris[j+b];
              if((a.mats[t.m].flags&1u)||(t.v[0].p.z<-.35f&&t.v[1].p.z<-.35f&&t.v[2].p.z<-.35f))
              {packed=false;break;}
            }
          }
          if(packed)projectKernel(&a.tris[j],lens,clip);
        }
        const auto& tri=a.tris[j];
        if(reflectionPass&&((a.mats[tri.m].flags&1u)||
          (tri.v[0].p.z<-.35f&&tri.v[1].p.z<-.35f&&tri.v[2].p.z<-.35f)))continue;
        transformed[i]++;
        CutVert ring[2][12];unsigned andCode=63,orCode=0;
        for(int k=0;k<3;k++){
          auto cp=packed ? u::Vec4{clip.c[k][0][lane],clip.c[k][1][lane],clip.c[k][2][lane],clip.c[k][3][lane]}
                         : lens.project(tri.v[k].p);
          ring[0][k]={cp,{float(k==1),float(k==2)}};
          auto mask=code(cp); andCode&=mask;orCode|=mask;
        }
        if(andCode)continue;
        int nn=3,side=0;
        for(int pk=0;pk<6&&nn>=3;pk++)if(orCode&(1u<<pk)){
          nn=clipEdge(ring[side],nn,ring[1-side],pk
#ifdef AK_COUNTERS
            ,&stats[k]
#endif
          );side=1-side;
        }
        for(int fan=1;fan+1<nn;fan++){
          ProjectedTri p{{ring[side][0],ring[side][fan],ring[side][fan+1]},j};
          float lo=1.e30f,hi=-1.e30f;
          bool valid=true,safe=true;
          std::array<u::Vec2,3> screen{};
          for(int vi=0;vi<3;vi++){
            auto cv=p.v[vi];
            if(!(cv.p.w>0)){valid=false;break;}
            float y=(1-cv.p.y/cv.p.w)*(.5f*h);
            if(!std::isfinite(y)){valid=false;break;}
            lo=std::min(lo,y);hi=std::max(hi,y);
            if(earlyCull){
              if(cv.p.z < -cv.p.w || cv.p.z > cv.p.w)safe=false;
              float inv=1.f/cv.p.w;
              screen[vi]={(cv.p.x*inv+1)*(.5f*w),(1-cv.p.y*inv)*(.5f*h)};
            }
          }
          if(!valid)continue;
          int y0=std::clamp(int(std::floor(lo))-1,0,h);
          int y1=std::clamp(int(std::ceil(hi))+2,0,h);
          if(y0<y1){
            if(earlyCull&&safe){
              auto box=fullcov::conservativePixelBounds(screen,{.x0=0,.x1=w,.y0=0,.y1=h});
              if(box.x0>=box.x1||box.y0>=box.y1){
#ifdef AK_COUNTERS
                ++stats[k].boxRejected;
#endif
                continue;
              }
              int old0=y0,old1=y1;
              y0=std::max(y0,box.y0);y1=std::min(y1,box.y1);
              if(y0>=y1){
#ifdef AK_COUNTERS
                ++stats[k].boxRejected;
#endif
                continue;
              }
#ifdef AK_COUNTERS
              stats[k].stripeRejected+=(stripe(old1-1)-stripe(old0))-(stripe(y1-1)-stripe(y0));
#endif
            }
            auto idx=uint32_t(out.size());out.push_back(p);
            for(unsigned k=stripe(y0);k<=stripe(y1-1);k++)group.stripes[k].push_back(idx);
          }
        }
      }
    }
  });
  for(auto& t:threads)t.join();threads.clear();
  auto projectSec=sec(start);
  auto binStart=Clock::now();
  size_t emitted=0,submitted=0;
  for(auto& group:projected){emitted+=group.tris.size();
    for(unsigned k=0;k<workers;k++)submitted+=group.stripes[k].size();}
  auto binSec=sec(binStart);
  auto drawStart=Clock::now();
  std::vector<float> depth(size_t(w)*h,0.f);
  u::BufferView buffer{std::span(vis),w,h,size_t(w)};
  for(unsigned k=0;k<workers;k++)threads.emplace_back([&,k]{
    int y0=int(size_t(h)*k/workers),y1=int(size_t(h)*(k+1)/workers);
    std::vector<Pending> pending(Batch);
    DrawParams un{pending.data(),depth.data(),y0,y1,true};
#ifdef AK_COUNTERS
    un.stats=&stats[k];
#endif
    u::RenderStorage<16384,64> st;auto ctx=st.Context();
    auto vs=u::MakeVertexShader<vertex>()(un);
    auto ps=u::MakeTriangleRasterizer<FragmentRaster>()(un);
    u::Pipeline pipeline;
    require(u::PreparePipeline(pipeline,vs,ps)==u::DrawResult::Success,"full pipeline failed");
    uint32_t corners[Batch];uint16_t indices[Batch];
    std::iota(std::begin(corners),std::end(corners),0u);
    std::iota(std::begin(indices),std::end(indices),uint16_t(0));
    const u::Stream attr[]={u::SoA("corner",corners)};
    int used=0;
    auto flush=[&]{
      if(!used)return;
#ifdef AK_COUNTERS
      ++stats[k].draw;
#endif
      u::Mesh m{attr,std::span(indices,used),size_t(used)};
      u::MeshBinding binding;
      require(u::BindMesh(binding,pipeline,m)==u::DrawResult::Success,"full bind failed");
      require(u::Draw(ctx,pipeline,binding,vs,ps,buffer)==u::DrawResult::Success,"full draw failed");
      used=0;
    };
    for(auto& group:projected)for(auto i:group.stripes[k]){
      const auto& p=group.tris[i];
      if(used+3>Batch)flush();
      for(auto v:p.v)pending[used++]={v,p.id};
    }
    flush();
  });
  for(auto& t:threads)t.join();
  auto elapsed=sec(start);
  std::cerr<<"FULL_RASTER pass="<<(reflectionPass?"reflection":"main")
    <<" workers="<<workers<<" visited="<<std::accumulate(visited.begin(),visited.end(),size_t(0))
    <<" transformed="<<std::accumulate(transformed.begin(),transformed.end(),size_t(0))
    <<" clipped="<<emitted<<" submitted="<<submitted
    <<" projectMs="<<1000*projectSec<<" binMs="<<1000*binSec<<" drawMs="<<1000*sec(drawStart)
    <<" totalMs="<<elapsed*1000<<"; ";
  #ifdef AK_COUNTERS
  auto sum=[&](size_t RasterCounters::*m){size_t n=0;for(auto& st:stats)n+=st.*m;return n;};
  std::cerr<<"COUNTERS pass="<<(reflectionPass?"reflection":"main")<<" worldVertex="<<3*std::accumulate(transformed.begin(),transformed.end(),size_t(0))<<" clipPlanes="<<sum(&RasterCounters::clipCalls)<<" clipNewVertices="<<sum(&RasterCounters::clipIntersections)<<" passThroughVS="<<sum(&RasterCounters::vs)<<" drawCalls="<<sum(&RasterCounters::draw)<<" rasterCalls="<<sum(&RasterCounters::raster)<<" rasterValid="<<sum(&RasterCounters::valid)<<" spans="<<sum(&RasterCounters::spans)<<" depthTests="<<sum(&RasterCounters::depthTests)<<" depthPass="<<sum(&RasterCounters::depthPass)<<" boxRejected="<<sum(&RasterCounters::boxRejected)<<" stripeRejected="<<sum(&RasterCounters::stripeRejected)<<" simdBlocks="<<sum(&RasterCounters::simdBlocks)<<" simdLanes="<<sum(&RasterCounters::simdLanes)<<" simdPass="<<sum(&RasterCounters::simdPass)<<" simdSpans="<<sum(&RasterCounters::simdSpans)<<"; ";
  #endif
  if(const char* capture=std::getenv("AK_CAPTURE_VIS")){
    std::string stem=std::string(capture)+(reflectionPass?".reflection":".main");
    std::ofstream f(stem+".vis",std::ios::binary);f.write(reinterpret_cast<const char*>(vis.data()),vis.size()*sizeof(VisPixel));require(bool(f),"visibility capture failed");
    std::ofstream d(stem+".depth",std::ios::binary);d.write(reinterpret_cast<const char*>(depth.data()),depth.size()*sizeof(float));require(bool(d),"depth capture failed");
  }
  return elapsed;
}
double rasterMode(const Assets& a,const std::vector<Cluster>& groups,const Lens& lens,
                  int w,int h,std::vector<VisPixel>& vis,bool reflectionPass=false,projection::Kernel projectKernel=nullptr){
  if(const char* e=std::getenv("AK_FULL_BUFFER");e&&std::string_view(e)!="0")
    return rasterFull(a,groups,lens,w,h,vis,reflectionPass,projectKernel);
  return raster(a,groups,lens,w,h,vis,reflectionPass);
}
