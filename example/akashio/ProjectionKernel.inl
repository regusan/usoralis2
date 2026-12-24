// AoS から可視グループ内の同じ頂点番号を横に集めて x/y/z/w を並列投影。
__attribute__((target(AK_TARGET), noinline, optimize("fp-contract=off")))
static void AK_PROJECT(const d::Tri* tris,const Lens& l,ClipBlock& out)
{
  static_assert(sizeof(d::Tri)==100 && offsetof(d::Tri,v)==4 &&
                sizeof(d::Vertex)==32 && offsetof(d::Vertex,p)==0 &&
                offsetof(V,x)==0 && offsetof(V,y)==4 && offsetof(V,z)==8);
  alignas(64) int indices[AK_LANES];
  for(int i=0;i<AK_LANES;++i)indices[i]=25*i;
  AK_INDEX ix; std::memcpy(&ix,indices,sizeof(ix));
  for(int start=0;start<16;start+=AK_LANES)
    for(int k=0;k<3;k++)
    {
      const auto& p=tris[start].v[k].p;
      auto x=AK_GATHER(&p.x,ix)-AK_SET(l.eye.x), y=AK_GATHER(&p.y,ix)-AK_SET(l.eye.y),
           z=AK_GATHER(&p.z,ix)-AK_SET(l.eye.z);
#define AK_DOT(v) (x*AK_SET(v.x)+y*AK_SET(v.y)+z*AK_SET(v.z))
      auto w=AK_DOT(l.f);
      AK_STORE(out.c[k][0]+start,AK_DOT(l.r)*AK_SET(l.sx));
      AK_STORE(out.c[k][1]+start,AK_DOT(l.up)*AK_SET(l.sy));
      AK_STORE(out.c[k][2]+start,w*AK_SET(l.A)+AK_SET(l.B));
      AK_STORE(out.c[k][3]+start,w);
#undef AK_DOT
    }
}
#undef AK_TARGET
#undef AK_PROJECT
#undef AK_LANES
#undef AK_INDEX
#undef AK_GATHER
#undef AK_SET
#undef AK_STORE
