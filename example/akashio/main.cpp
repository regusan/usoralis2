#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numeric>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <usoralis/Renderer.hpp>
#include <vector>
#include "material_patches.hpp"
#include "scene.hpp"
#include "visibility.hpp"
namespace fs = std::filesystem;
namespace d = demo;
namespace u = usoralis;
using V = ak::Vec3;
using V2 = ak::Vec2;
using Clock = std::chrono::steady_clock;
double sec(Clock::time_point a)
{
  return std::chrono::duration<double>(Clock::now() - a).count();
}
V add3(V a, V b)
{
  return {a.x + b.x, a.y + b.y, a.z + b.z};
}
V sub3(V a, V b)
{
  return {a.x - b.x, a.y - b.y, a.z - b.z};
}
V mul3(V a, float s)
{
  return {a.x * s, a.y * s, a.z * s};
}
float dot3(V a, V b)
{
  return a.x * b.x + a.y * b.y + a.z * b.z;
}
V cross3(V a, V b)
{
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
V norm3(V a)
{
  return mul3(a, 1.0f / std::sqrt(std::max(1.e-20f, dot3(a, a))));
}
V mix3(V a, V b, float f)
{
  return add3(mul3(a, 1 - f), mul3(b, f));
}
V interp(V a, V b, V c, float i, float j)
{
  return add3(a, add3(mul3(sub3(b, a), i), mul3(sub3(c, a), j)));
}
V2 interp2(V2 a, V2 b, V2 c, float i, float j)
{
  return {a.x + (b.x - a.x) * i + (c.x - a.x) * j,
          a.y + (b.y - a.y) * i + (c.y - a.y) * j};
}
void require(bool test, const char* msg)
{
  if (!test)
  {
    throw std::runtime_error(msg);
  }
}
template <class T>
void readN(std::ifstream& f, T* p, size_t n)
{
  require(n <= std::numeric_limits<std::streamsize>::max() / sizeof(T),
          "bad size");
  require(bool(f.read(reinterpret_cast<char*>(p), n * sizeof(T))),
          "truncated file");
}
struct Assets
{
  std::vector<ak::Material> mats;
  std::vector<d::Camera> cams;
  std::vector<d::Tri> tris;
  std::vector<ak::Texture> tex;
};
Assets load(const fs::path& dir)
{
  Assets a;
  std::ifstream f(dir / "scene.bin", std::ios::binary);
  require(bool(f), "missing scene.bin");
  char sig[8];
  uint32_t n[3];
  readN(f, sig, 8);
  readN(f, n, 3);
  require(!std::memcmp(sig, "AKUS2V01", 8) && n[0] > 0 && n[0] < 65536 &&
              n[1] < 20000000 && n[2] < 1024,
          "unsupported scene");
  a.mats.resize(n[0]);
  a.tris.resize(n[1]);
  a.cams.resize(n[2]);
  readN(f, a.mats.data(), n[0]);
  readN(f, a.cams.data(), n[2]);
  readN(f, a.tris.data(), n[1]);
  for (auto& t : a.tris)
  {
    require(t.m < a.mats.size(), "invalid material ID");
  }
  int nt = -1;
  for (auto& m : a.mats)
  {
    m.name[127] = 0;
    nt = std::max({nt, m.textureIndex, m.normalIndex, m.roughnessIndex});
  }
  require(nt < 4096, "bad texture count");
  a.tex.resize(nt + 1);
  for (int i = 0; i <= nt; ++i)
  {
    char fn[32];
    std::snprintf(fn, sizeof fn, "tex_%04d.ppm", i);
    std::ifstream t(dir / fn, std::ios::binary);
    if (!t)
    {
      continue;
    }
    auto& x = a.tex[i];
    std::string magic;
    int mx;
    t >> magic >> x.width >> x.height >> mx;
    t.get();
    require(magic == "P6" && mx == 255 && x.width > 0 && x.height > 0 &&
                x.width <= 8192 && x.height <= 8192,
            "bad PPM");
    x.rgb.resize(size_t(x.width) * x.height * 3);
    readN(t, x.rgb.data(), x.rgb.size());
  }
  for (auto& m : a.mats)
  {
    for (int id : {m.textureIndex, m.normalIndex, m.roughnessIndex})
    {
      if (id >= 0)
      {
        require(!a.tex[id].rgb.empty(), "missing referenced PPM");
      }
    }
  }
  ApplyAkashioMaterialPatches(a.mats);
  for(auto& m:a.mats)ak::preparePbrMaterial(m);
  for (auto& c : a.cams)
  {
    c.name[95] = 0;
  }
  return a;
}
struct Lens
{
  V eye, f, r, up;
  float sx, sy, A, B, nearZ = .2f, farZ = 12000;
  Lens(const d::Camera& c, int w, int h)
  {
    eye = c.eye;
    f = norm3(c.forward);
    r = norm3(cross3(f, c.up));
    up = norm3(cross3(r, f));
    sx = 1 / std::tan(c.fovX * .5f);
    sy = sx * w / h;
    nearZ = c.name[0] == 'K' ? .24f : 1.2f;
    A = (farZ + nearZ) / (farZ - nearZ);
    B = -2 * nearZ * farZ / (farZ - nearZ);
  }
  u::Vec4 project(V p) const
  {
    auto d = sub3(p, eye);
    float z = dot3(d, f);
    return {dot3(d, r) * sx, dot3(d, up) * sy, z * A + B, z};
  }
  V ray(float nx, float ny) const
  {
    return norm3(add3(f, add3(mul3(r, nx / sx), mul3(up, ny / sy))));
  }
};
struct Cluster
{
  uint32_t start, count;
  V lo, hi;
};
constexpr uint32_t GROUP = 256;
std::vector<Cluster> clusters(const Assets& a)
{
  std::vector<Cluster> out;
  for (uint32_t j = 0; j < a.tris.size(); j += GROUP)
  {
    Cluster c{j,
              uint32_t(std::min(size_t(GROUP), a.tris.size() - j)),
              {1.e30f, 1.e30f, 1.e30f},
              {-1.e30f, -1.e30f, -1.e30f}};
    for (uint32_t k = 0; k < c.count; k++)
    {
      for (auto& v : a.tris[j + k].v)
      {
        auto p = v.p;
        c.lo = {std::min(c.lo.x, p.x), std::min(c.lo.y, p.y),
                std::min(c.lo.z, p.z)};
        c.hi = {std::max(c.hi.x, p.x), std::max(c.hi.y, p.y),
                std::max(c.hi.z, p.z)};
      }
    }
    out.push_back(c);
  }
  return out;
}
bool inside(const Lens& l, const Cluster& c)
{
  V cent = sub3(mul3(add3(c.lo, c.hi), .5f), l.eye),
    rad = mul3(sub3(c.hi, c.lo), .5f);
  auto maxDot = [&](V n)
  {
    return dot3(cent, n) + std::abs(n.x) * rad.x + std::abs(n.y) * rad.y +
           std::abs(n.z) * rad.z;
  };
  return maxDot(l.f) >= l.nearZ && maxDot(mul3(l.f, -1)) >= -l.farZ &&
         maxDot(add3(l.f, mul3(l.r, l.sx))) >= 0 &&
         maxDot(sub3(l.f, mul3(l.r, l.sx))) >= 0 &&
         maxDot(add3(l.f, mul3(l.up, l.sy))) >= 0 &&
         maxDot(sub3(l.f, mul3(l.up, l.sy))) >= 0;
}
#include "water_lod.hpp"
#include "opaque_lod.hpp"
struct In
{
  uint32_t corner;
};
struct Out
{
  u::Vec4 clipPosition;
  u::Vec2 bary;
  uint32_t id;
};
struct PixIn
{
  u::Vec2 bary;
  USORALIS_INTERPOLATION(u::Flat) uint32_t id;
};
struct VisPixel
{
  float b, c;
  uint32_t id = UINT32_MAX;
};
struct CutVert
{
  u::Vec4 p;
  u::Vec2 bary;
};
struct Pending
{
  CutVert v;
  uint32_t id;
};
inline bool gEarlyPixelBoxCull=false;
struct alignas(64) RasterCounters {size_t vs=0,raster=0,valid=0,spans=0,depthTests=0,depthPass=0,draw=0,clipCalls=0,clipIntersections=0,boxRejected=0,stripeRejected=0,simdBlocks=0,simdLanes=0,simdPass=0,simdSpans=0;};
struct DrawParams
{
  const Pending* data;
  float* depth = nullptr;
  int minRow=0,maxRow=std::numeric_limits<int>::max();
  bool fullCoverage=false;
#ifdef AK_COUNTERS
  RasterCounters* stats=nullptr;
#endif
};
Out vertex(const In& in, const DrawParams& un)
{
  #ifdef AK_COUNTERS
  if(un.stats)++un.stats->vs;
  #endif
  auto& c = un.data[in.corner];
  return {c.v.p, c.v.bary, c.id};
}
VisPixel pixel(const PixIn& pi, const DrawParams&)
{
  return {pi.bary.x, pi.bary.y, pi.id};
}
#include "fragment_raster.hpp"
// Clip in homogeneous space. The attribute pair is a basis for the original
// triangle, not for the clipped fan, so textures/normals are continuous across
// tiles and cuts.
float distancePlane(u::Vec4 p, int k)
{
  float v = p[k / 2];
  return (k % 2 ? p.w - v : p.w + v);
}
unsigned code(u::Vec4 p)
{
  return (p.x < -p.w) | ((p.x > p.w) << 1) | ((p.y < -p.w) << 2) |
         ((p.y > p.w) << 3) | ((p.z < -p.w) << 4) | ((p.z > p.w) << 5);
}
int clipEdge(const CutVert* in, int n, CutVert* out, int plane, RasterCounters* stats=nullptr)
{
  #ifdef AK_COUNTERS
  if(stats)++stats->clipCalls;
  #endif
  int used = 0;
  auto prev = in[n - 1];
  float f0 = distancePlane(prev.p, plane);
  for (int i = 0; i < n; i++)
  {
    auto cur = in[i];
    float f1 = distancePlane(cur.p, plane);
    if ((f0 < 0) != (f1 < 0))
    {
      #ifdef AK_COUNTERS
      if(stats)++stats->clipIntersections;
      #endif
      float t = f0 / (f0 - f1);
      out[used++] = {prev.p + (cur.p - prev.p) * t,
                     prev.bary + (cur.bary - prev.bary) * t};
    }
    if (f1 >= 0)
    {
      out[used++] = cur;
    }
    prev = cur;
    f0 = f1;
  }
  return used;
}
double raster(const Assets& a, const std::vector<Cluster>& groups,
              const Lens& lens, int w, int h, std::vector<VisPixel>& vis,
              bool reflectionPass = false)
{
  const auto t = Clock::now();
  constexpr int Tile = 448, Batch = 3072;
  int cols = (w + Tile - 1) / Tile, rows = (h + Tile - 1) / Tile;
  std::atomic<int> next{0};
  std::atomic<size_t> emitted{0};
  std::vector<std::thread> workers;
  for (unsigned wn = 0;
       wn < std::min<unsigned>(
                std::clamp(std::thread::hardware_concurrency(), 1u, 9u),
                cols * rows);
       ++wn)
  {
    workers.emplace_back(
        [&]()
        {
          // Four planes per tile accelerate rejection; clip coordinates are
          // remapped, never the mesh.
          std::vector<Pending> pending(Batch);
          DrawParams un{pending.data()};
          u::RenderStorage<16384, 64> st;
          auto ctx = st.Context();
          auto vs = u::MakeVertexShader<vertex>()(un);
          auto ps = u::MakeTriangleRasterizer<FragmentRaster>()(un);
          u::Pipeline pipeline;
          require(
              u::PreparePipeline(pipeline, vs, ps) == u::DrawResult::Success,
              "prepare pipeline failed");
          uint32_t corners[Batch];
          uint16_t indices[Batch];
          std::iota(std::begin(corners), std::end(corners), 0u);
          std::iota(std::begin(indices), std::end(indices), uint16_t(0));
          const u::Stream attr[] = {u::SoA("corner", corners)};
          int tile = 0;
          size_t cnt = 0;
          while ((tile = next.fetch_add(1)) < cols * rows)
          {
            int x0 = (tile % cols) * Tile, y0 = (tile / cols) * Tile,
                cw = std::min(Tile, w - x0), ch = std::min(Tile, h - y0);
            float xs = float(w) / cw, ys = float(h) / ch,
                  xoff = float(w - 2 * x0 - cw) / cw,
                  yoff = float(2 * y0 + ch - h) / ch;
            V rx = mul3(lens.r, lens.sx * xs), uy = mul3(lens.up, lens.sy * ys);
            V plane[] = {add3(rx, mul3(lens.f, xoff + 1)),
                         sub3(mul3(lens.f, 1 - xoff), rx),
                         add3(uy, mul3(lens.f, yoff + 1)),
                         sub3(mul3(lens.f, 1 - yoff), uy)};
            std::vector<float> depth(size_t(cw) * ch, 0.f);
            un.depth = depth.data();
            std::vector<VisPixel> color(size_t(cw) * ch);
            u::BufferView buffer{std::span(color), cw, ch, size_t(cw)};
            int used = 0;
            auto flush = [&]()
            {
              if (!used)
              {
                return;
              }
              u::Mesh m{attr, std::span(indices, used),
                        static_cast<size_t>(used)};
              u::MeshBinding binding;
              require(
                  u::BindMesh(binding, pipeline, m) == u::DrawResult::Success,
                  "bind failed");
              require(u::Draw(ctx, pipeline, binding, vs, ps, buffer) ==
                          u::DrawResult::Success,
                      "us2 draw failed");
              cnt += used / 3;
              used = 0;
            };
            auto emit = [&](const CutVert* p, int i, uint32_t id)
            {
              if (used + 3 > Batch)
              {
                flush();
              }
              pending[used++] = {p[0], id};
              pending[used++] = {p[i], id};
              pending[used++] = {p[i + 1], id};
            };
            for (auto& g : groups)
            {
              V center = sub3(mul3(add3(g.hi, g.lo), .5f), lens.eye);
              V radii = mul3(sub3(g.hi, g.lo), .5f);
              bool reject = !inside(lens, g);
              for (auto nn : plane)
              {
                reject |= dot3(nn, center) + std::abs(nn.x) * radii.x +
                              std::abs(nn.y) * radii.y +
                              std::abs(nn.z) * radii.z <
                          0;
              }
              if (reject)
              {
                continue;
              }
              for (uint32_t j = g.start; j < g.start + g.count; j++)
              {
                const auto& tri = a.tris[j];
                if (reflectionPass &&
                    ((a.mats[tri.m].flags & 1u) ||
                     (tri.v[0].p.z < -.35f && tri.v[1].p.z < -.35f &&
                      tri.v[2].p.z < -.35f)))
                {
                  continue;
                }
                CutVert ring[2][12];
                unsigned andCode = 63, orCode = 0;
                for (int k = 0; k < 3; k++)
                {
                  auto cp = lens.project(tri.v[k].p);
                  cp.x = cp.x * xs + cp.w * xoff;
                  cp.y = cp.y * ys + cp.w * yoff;
                  ring[0][k] = {cp, {float(k == 1), float(k == 2)}};
                  auto mask = code(cp);
                  andCode &= mask;
                  orCode |= mask;
                }
                if (andCode)
                {
                  continue;
                }
                if (!orCode)
                {
                  emit(ring[0], 1, j);
                  continue;
                }
                int nn = 3, side = 0;
                for (int pk = 0; pk < 6 && nn >= 3; pk++)
                {
                  if (orCode & (1u << pk))
                  {
                    nn = clipEdge(ring[side], nn, ring[1 - side], pk);
                    side = 1 - side;
                  }
                }
                for (int k = 1; k + 1 < nn; k++)
                {
                  emit(ring[side], k, j);
                }
              }
            }
            flush();
            for (int yy = 0; yy < ch; yy++)
            {
              std::copy_n(color.data() + size_t(yy) * cw, cw,
                          vis.data() + size_t(y0 + yy) * w + x0);
            }
          }
          emitted.fetch_add(cnt);
        });
  }
  for (auto& tt : workers)
  {
    tt.join();
  }
  std::cerr << "us2 clipped triangles (all tiles) " << emitted << " / source "
            << a.tris.size() << "; ";
  return sec(t);
}
#include "full_raster.hpp"
struct Color
{
  unsigned char r, g, b;
};
Color rgb8(V rgb)
{
  auto c = [](float a)
  {
    return static_cast<unsigned char>(std::clamp(a * 255 + .5f, 0.f, 255.f));
  };
  return {c(rgb.x), c(rgb.y), c(rgb.z)};
}
#include "ToneSimd.hpp"
void writeppm(const fs::path& out, const std::vector<Color>& image, int w,
              int h)
{
  std::ofstream f(out, std::ios::binary);
  f << "P6\n" << w << " " << h << "\n255\n";
  f.write((const char*)image.data(), image.size() * 3);
  require(bool(f), "unable to write image");
}
struct Surface
{
  V world, n, tangent;
  V2 uv;
  float sign;
  uint32_t mat;
};
struct TangentEntry{uint32_t id=UINT32_MAX;V t={};float sign=1;};
using TangentCache=std::array<TangentEntry,8>;
Surface surface(const Assets& a, VisPixel gp,TangentCache* cache=nullptr)
{
  const auto& tri = a.tris[gp.id];
  const auto& v = tri.v;
  auto& m = a.mats[tri.m];
  float b = gp.b, c = gp.c;
  V n = norm3(interp(v[0].n, v[1].n, v[2].n, b, c)), t = {};
  float sg = 1;
  if (m.normalIndex >= 0 && !(m.flags & 4u))
  {
    TangentEntry* ce=cache? &(*cache)[gp.id%cache->size()] : nullptr;
    if(ce && ce->id==gp.id){t=ce->t; sg=ce->sign;}
    else{
    V e1 = sub3(v[1].p, v[0].p), e2 = sub3(v[2].p, v[0].p);
    float u1 = v[1].uv.x - v[0].uv.x, u2 = v[2].uv.x - v[0].uv.x,
          v1 = v[1].uv.y - v[0].uv.y, v2 = v[2].uv.y - v[0].uv.y,
          det = u1 * v2 - u2 * v1;
    sg = det < 0 ? -1.f : 1.f;
    if (std::abs(det) > 1.e-10f)
    {
      t = norm3(mul3(sub3(mul3(e1, v2), mul3(e2, v1)), sg));
    }
    if(ce)*ce={gp.id,t,sg};
    }
  }
  return {interp(v[0].p, v[1].p, v[2].p, b, c),     n,  t,
          interp2(v[0].uv, v[1].uv, v[2].uv, b, c), sg, tri.m};
}
template <class F>
void rows(int h, F fn)
{
  unsigned n = std::clamp(std::thread::hardware_concurrency(), 1u, 9u);
  std::vector<std::thread> v;
  std::atomic<int> next{0};
  for (unsigned i = 0; i < n; ++i)
  {
    v.emplace_back(
        [&]
        {
          int y;
          while ((y = next.fetch_add(4)) < h)
          {
            for (int j = y; j < std::min(h, y + 4); ++j)
            {
              fn(j);
            }
          }
        });
  }
  for (auto& t : v)
  {
    t.join();
  }
}
struct ReflectPixel
{
  V radiance{};
  float coverage = 0;
};
ReflectPixel mirrorSample(const std::vector<ReflectPixel>& v, int w, int h,
                          float x, float y)
{
  int X = int(std::floor(x)), Y = int(std::floor(y));
  if (X < 0 || Y < 0 || X + 1 >= w || Y + 1 >= h)
  {
    return {};
  }
  float fx = x - X, fy = y - Y;
  V rgb = {};
  float alpha = 0;
  for (int j = 0; j < 2; j++)
  {
    for (int i = 0; i < 2; i++)
    {
      float s = (i ? fx : 1 - fx) * (j ? fy : 1 - fy);
      auto& a = v[(Y + j) * w + X + i];
      rgb = add3(rgb, mul3(a.radiance, a.coverage * s));
      alpha += a.coverage * s;
    }
  }
  return {mul3(rgb, 1.f / std::max(.001f, alpha)), alpha};
}
#include "antialias.hpp"
int main(int argc, char** argv)
{
  try
  {
    if (argc < 3)
    {
      std::cerr << "usage: akashio DATA_DIR list | CAMERA_PREFIX [WIDTH HEIGHT "
                   "output.ppm [frames]]\n";
      return 2;
    }
    auto start = Clock::now();
    auto a = load(argv[1]);
    std::string view = argv[2];
    if (view == "list")
    {
      for (auto& c : a.cams)
      {
        std::cout << c.name << "\n";
      }
      return 0;
    }
    const d::Camera* cam = nullptr;
    for (auto& c : a.cams)
    {
      if (std::string(c.name).starts_with(view))
      {
        cam = &c;
        break;
      }
    }
    require(cam, "unknown camera prefix (use list)");
    int w = argc > 3 ? std::stoi(argv[3]) : 960,
        h = argc > 4 ? std::stoi(argv[4]) : 616,
        frames = argc > 6 && std::string(argv[6]) != "stream"
                     ? std::stoi(argv[6])
                     : 1;
    bool stream = argc > 6 && std::string(argv[6]) == "stream";
    require(
        w > 0 && w <= 4096 && h > 0 && h <= 4096 && frames > 0 && frames <= 200,
        "invalid dimensions/frame count");
    fs::path out = argc > 5 ? argv[5] : "akashio.ppm";
    ak::loadSky((fs::path(argv[1]) / "sky.pfm").string());
    V light = norm3({.226253f, .816477f, .531202f});
    auto groups = clusters(a);
    double loadTime = sec(start);
    auto t = Clock::now();
    V hdrLight = norm3({.798175f, .371824f, .473987f});
    d::Visibility shadows(a.tris, a.mats, light),
        hdrShadows(a.tris, a.mats, hdrLight);
    std::cerr << "load+clusters " << loadTime
              << "s; static raster shadow build " << sec(t) << "s\n";
    std::unique_ptr<WaterLod> lod;
    if(const char* mode=std::getenv("AK_LOD"); mode && std::string_view(mode)!="0"){
      try { lod=std::make_unique<WaterLod>(a); }
      catch(const std::exception& e){ std::cerr<<"LOD_FALLBACK "<<e.what()<<"\n"; }
    }
    std::unique_ptr<OpaqueLod> opaqueLod;
    if(const char* e=std::getenv("AK_OPAQUE_LOD");e&&lod){
      try{opaqueLod=std::make_unique<OpaqueLod>(a,*lod,e);}
      catch(const std::exception& ex){std::cerr<<"OPAQUE_FALLBACK "<<ex.what()<<"\n";}
    }
    if(const char* c=std::getenv("AK_EMPTY_PIXEL_CULL"))gEarlyPixelBoxCull=std::atoi(c)!=0;
    int visMinimum=std::getenv("AK_VIS_MIN_SPAN")?std::atoi(std::getenv("AK_VIS_MIN_SPAN")):8;
    vis_simd::Select(std::getenv("AK_VIS")?std::getenv("AK_VIS"):"scalar",visMinimum);
    std::vector<Color> img(size_t(w) * h);
    if (stream)
    {
      std::cout << "READY" << std::endl;
    }
    for (int frame = 0; stream || frame < frames; frame++)
    {
      auto cur = *cam;
      std::string toneMode = std::getenv("AK_TONE") ? std::getenv("AK_TONE") : "scalar";
      if (stream)
      {
        std::string line;
        if (!std::getline(std::cin, line) || line == "quit")
        {
          break;
        }
        if(line.starts_with("vis ")){std::istringstream args(line.substr(4));std::string m;int minimum=8;if(args>>m){args>>minimum;vis_simd::Select(m,minimum);std::cout<<"VIS OK"<<std::endl;continue;}}
        if(line=="cull 0"||line=="cull 1"){gEarlyPixelBoxCull=line.back()=='1';std::cout<<"CULL OK"<<std::endl;continue;}
        if(line.starts_with("policy ")&&opaqueLod){
          std::istringstream opt(line.substr(7));float target,err;int sphere;
          if(opt>>target>>err>>sphere && target>=0 && target<=10000 && err>=0 && err<=10){
            opaqueLod->enabled=target>0;opaqueLod->pixelsPerTriangle=std::max(1.f,target);opaqueLod->errorPx=err;opaqueLod->sphere=sphere!=0;
            std::cout<<"POLICY OK"<<std::endl;continue;
          }
          std::cout<<"ERROR invalid policy"<<std::endl;continue;
        }
        std::istringstream in(line);
        std::string tag;
        if (!(in >> tag >> cur.eye.x >> cur.eye.y >> cur.eye.z >>
              cur.forward.x >> cur.forward.y >> cur.forward.z >> cur.up.x >>
              cur.up.y >> cur.up.z >> cur.fovX) ||
            tag != "pose" || !(cur.fovX > .05f && cur.fovX < 3.0f) ||
            dot3(cur.forward, cur.forward) < .01f ||
            dot3(cross3(cur.forward, cur.up), cross3(cur.forward, cur.up)) <
                .001f)
        {
          std::cout << "ERROR invalid pose" << std::endl;
          continue;
        }
        // 既存の pose 書式の末尾に任意の方式を指定できる。
        std::string overrideMode;
        if (in >> overrideMode) toneMode = overrideMode;
      }
      auto projectMode = std::getenv("AK_PROJECT") ? std::string(std::getenv("AK_PROJECT")) : toneMode;
      auto projectKernel = projection::Select(projectMode);
      auto toneKernel = tone::Select(toneMode);
      const char* capture = std::getenv("AK_CAPTURE_HDR");
      std::vector<V> hdrCapture(capture ? size_t(w)*h : 0);
      auto ft = Clock::now();
      Lens lens(cur, w, h);
      // One coverage and depth sample per pixel.
      std::vector<VisPixel> g(size_t(w)*h);
      std::vector<Cluster> chosen;
      if(lod)chosen=lod->choose(lens,w,h);
      if(opaqueLod&&opaqueLod->enabled){auto replacement=opaqueLod->choose(lens,w,h,false);
        replacement.insert(replacement.end(),chosen.begin()+lod->opaqueGroups.size(),chosen.end());
        chosen=std::move(replacement);}
      const auto& frameGroups=lod?chosen:groups;
      auto rast = rasterMode(a, frameGroups, lens, w, h, g, false, projectKernel);
      auto t0 = Clock::now();
      size_t covered = 0;
      auto shadeSample = [&](const Surface& sf, V eye,ak::WaterCache* wc=nullptr)
      {
        return ak::shade(a.mats[sf.mat], a.tex, sf.world, sf.n, sf.uv, eye,
                         light, shadows.sun(sf.world, sf.n, light), sf.tangent,
                         sf.sign, hdrShadows.sun(sf.world, sf.n, hdrLight),wc);
      };
      // One reduced-resolution mirrored raster pass for opaque geometry. No ray
      // queries. Skip it altogether on deck cameras that cannot see water.
      size_t wet = 0;
      for (size_t i = 0; i < g.size(); i += 23)
      {
        wet +=
            (g[i].id != UINT32_MAX && (a.mats[a.tris[g[i].id].m].flags & 1u));
      }
      int mw = std::max(1, (w + 2) / 3), mh = std::max(1, (h + 2) / 3);
      d::Camera mc = cur;
      mc.eye.z = -mc.eye.z;
      mc.forward.z = -mc.forward.z;
      mc.up = {-mc.up.x, -mc.up.y, mc.up.z};
      Lens mirrored(mc, mw, mh);
      std::vector<ReflectPixel> mirror;
      double reflectTime = 0;
      std::vector<size_t> reflectionShade(mh);
      if (wet * 23 > g.size() / 50)
      {
        auto rt = Clock::now();
        std::vector<VisPixel> mg(size_t(mw) * mh);
        std::vector<Cluster> reflected;
        if(opaqueLod&&opaqueLod->enabled)reflected=opaqueLod->choose(mirrored,mw,mh,true);
        rasterMode(a, (opaqueLod&&opaqueLod->enabled)?reflected:(lod?lod->opaqueGroups:groups), mirrored, mw, mh, mg, true, projectKernel);
        mirror.resize(mg.size());
        rows(mh,
             [&](int y)
             {
               TangentCache tc{};
               for (int x = 0; x < mw; ++x)
               {
                 size_t i = size_t(y) * mw + x;
                 if (mg[i].id == UINT32_MAX)
                 {
                   continue;
                 }
                 auto sf = surface(a, mg[i],&tc);
                 if (sf.world.z < -.25f)
                 {
                   continue;
                 }
                 mirror[i] = {shadeSample(sf, mirrored.eye), 1.f};reflectionShade[y]++;
               }
             });
        reflectTime = sec(rt);
      }
      auto lt = Clock::now();
      // Optional per-pixel inspection, zero bytes in normal operation:
      // uint32 face ID, float32 bary1, bary2, then R/G cascade visibility, N.z.
      struct Probe
      {
        uint32_t id;
        float b, c, s, h, n;
      };
      std::vector<Probe> probe;
      const char* debugOut = std::getenv("AKASHIO_DIAGNOSTIC");
      if (debugOut)
      {
        probe.resize(size_t(w) * h);
      }
      std::vector<size_t> shadeCalls(h),waterCalls(h),skyCalls(h);
      rows(h,
           [&](int y)
           {
             TangentCache tc{};
             size_t shaded=0,waterShaded=0,skyShaded=0;
             tone::ToneBlock block;
             for (int x = 0; x < w; x++)
             {
               auto pi = size_t(y) * w + x;
               VisPixel gp = g[pi];
               V col;
                 if (gp.id == UINT32_MAX)
                 {
                   ++skyShaded;
                   col = ak::sky(lens.ray((2.f * (x + .5f)) / w - 1,
                                          1 - (2.f * (y + .5f)) / h),
                                 light);
                 }
                 else
                 {
                   auto sf = surface(a, gp,&tc);
                   ++shaded;waterShaded+=(a.mats[sf.mat].flags&1u)!=0;
                   ak::WaterCache wc;
                   col = shadeSample(sf, lens.eye, &wc);
                   if ((a.mats[sf.mat].flags & 1u) && !mirror.empty())
                   {
                     auto cp = mirrored.project({sf.world.x, sf.world.y, 0});
                     if (cp.w > 0)
                     {
                       float range = std::sqrt(dot3(sub3(sf.world, lens.eye),
                                                    sub3(sf.world, lens.eye)));
                       float gain =
                           std::clamp(12.f / (1.f + range * .012f), 2.f, 10.f);
                       float px = (cp.x / cp.w + 1) * mw * .5f - .5f +
                                  (sf.n.x * .55f + sf.n.y * .45f) * gain;
                       float py =
                           (1 - cp.y / cp.w) * mh * .5f - .5f + sf.n.y * gain;
                       auto rs = mirrorSample(mirror, mw, mh, px, py);
                       if (rs.coverage > 0)
                       {
                         col = ak::applyWaterReflection(
                             col, rs.radiance, sf.world, sf.n, lens.eye, light,
                             rs.coverage,&wc);
                       }
                     }
                   }
                 }
               if (debugOut)
               {
                 auto& z = probe[pi];
                 z = {gp.id, gp.b, gp.c, 1, 1, 0};
                 if (gp.id != UINT32_MAX)
                 {
                   auto sp = surface(a, gp);
                   z.s = shadows.sun(sp.world, sp.n, light);
                   z.h = hdrShadows.sun(sp.world, sp.n, hdrLight);
                   z.n = sp.n.z;
                 }
               }
               if (capture) hdrCapture[pi] = col;
               if (toneKernel == tone::Scalar)
               {
                 img[pi] = rgb8(ak::tonemap(col, .732f));
               }
               else
               {
                 int lane = x % 32;
                 block.rgb[0][lane]=col.x; block.rgb[1][lane]=col.y; block.rgb[2][lane]=col.z;
                 if (lane == 31) toneKernel(block, img.data()+pi-31);
                 else if (x == w-1)
                   for (int k=0;k<=lane;++k) img[pi-lane+k]=tone::ToneOne(block,k);
               }
             }
             shadeCalls[y]=shaded;waterCalls[y]=waterShaded;skyCalls[y]=skyShaded;
           });
      if (capture)
      {
        static_assert(sizeof(V)==12);
        std::ofstream file(capture, std::ios::binary);
        file.write(reinterpret_cast<const char*>(hdrCapture.data()), hdrCapture.size()*sizeof(V));
        require(bool(file), "HDR capture failed");
      }
      if (debugOut)
      {
        std::ofstream diag(debugOut, std::ios::binary);
        diag.write(reinterpret_cast<const char*>(probe.data()),
                   probe.size() * sizeof(Probe));
      }
      std::cerr << "reflect=" << reflectTime << "s; ";
      double lightTime = sec(lt);
      edgeAA(img, w, h);
      for (auto& v : g)
      {
        covered += v.id != UINT32_MAX;
      }
      std::cerr << "camera=" << cam->name << " frame=" << frame << " " << w
                << "x" << h << " msaa=1 tone=" << toneMode << " project=" << projectMode
                << " vis="<<vis_simd::mode<<" visMin="<<vis_simd::minSpan<<" ras=" << rast << "s lighting=" << lightTime
                << "s total=" << sec(ft) << "s covered=" << covered
                << " shade=" << std::accumulate(shadeCalls.begin(),shadeCalls.end(),size_t(0))
                << " water=" << std::accumulate(waterCalls.begin(),waterCalls.end(),size_t(0))
                << " sky=" << std::accumulate(skyCalls.begin(),skyCalls.end(),size_t(0))
                << " reflectionShade="<<std::accumulate(reflectionShade.begin(),reflectionShade.end(),size_t(0)) << "\n";
      if (stream)
      {
        double elapsed = sec(ft);
        auto tmp = out.string() + ".tmp";
        writeppm(tmp, img, w, h);
        fs::rename(tmp, out);
        std::cout << "FRAME " << elapsed << std::endl;
      }
    }
    if (!stream)
    {
      writeppm(out, img, w, h);
    }
    return 0;
  }
  catch (const std::exception& e)
  {
    std::cerr << "ERROR: " << e.what() << "\n";
    return 1;
  }
}
