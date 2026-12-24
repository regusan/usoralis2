#pragma once
// AKASHIO study, CPU pixel shading. No changes to uSolaris2.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <limits>
#include <string>
#include <string_view>
#include <vector>
namespace ak
{
struct Vec2
{
  float x, y;
};
struct Vec3
{
  float x, y, z;
};
struct Material
{
  float baseRGBA[4], metallic, roughness, emissionRGB[3], emissionStrength;
  int32_t textureIndex, normalIndex, roughnessIndex;
  uint32_t flags;
  char name[128];
};
static_assert(sizeof(Material) == 184);
struct Texture
{
  int width = 0, height = 0;
  std::vector<uint8_t> rgb;
};

#ifndef AK_PBR_FAST
#define AK_PBR_FAST 1
#endif
// Set on the in-memory copy once, after all material patches and texture validation.
inline constexpr uint32_t runtimeKB=1u<<30, runtimeWeathered=1u<<29;
inline void preparePbrMaterial(Material& m){
 std::string_view name(m.name,std::find(m.name,m.name+128,'\0')-m.name);
 m.flags &= ~(runtimeKB|runtimeWeathered);
 if(name.starts_with("KB")) m.flags|=runtimeKB;
 if(name.find("rubber")==name.npos && name.find("letter")==name.npos &&
    name.find("stencil")==name.npos && name.find("glass")==name.npos &&
    (name.starts_with("KB")||name.starts_with("D4 pilot")||name.starts_with("P /")||name.starts_with("M_")))
   m.flags|=runtimeWeathered;
}
inline constexpr float pi = 3.14159265358979323846f;
// Source environment's solar disk (radiance integrated over pixel solid angle
// around the measured HDR peak). Shadowed separately by a second raster map.
inline constexpr Vec3 hdrSunDir{.798175f, .371824f, .473987f};
inline constexpr Vec3 hdrSunEnergy{17.578f, 16.890f, 14.917f};
inline constexpr Vec3 supplementalSunEnergy{5.8f, 5.423f, 4.756f};
inline Vec3 operator+(Vec3 a, Vec3 b)
{
  return {a.x + b.x, a.y + b.y, a.z + b.z};
}
inline Vec3 operator-(Vec3 a, Vec3 b)
{
  return {a.x - b.x, a.y - b.y, a.z - b.z};
}
inline Vec3 operator-(Vec3 a)
{
  return {-a.x, -a.y, -a.z};
}
inline Vec3 operator*(Vec3 a, Vec3 b)
{
  return {a.x * b.x, a.y * b.y, a.z * b.z};
}
inline Vec3 operator*(Vec3 a, float b)
{
  return {a.x * b, a.y * b, a.z * b};
}
inline Vec3 operator*(float b, Vec3 a)
{
  return a * b;
}
inline Vec3 operator/(Vec3 a, float b)
{
  return a * (1.f / b);
}
inline Vec3 operator/(Vec3 a, Vec3 b)
{
  return {a.x / b.x, a.y / b.y, a.z / b.z};
}
inline float dot(Vec3 a, Vec3 b)
{
  return a.x * b.x + a.y * b.y + a.z * b.z;
}
inline Vec3 cross(Vec3 a, Vec3 b)
{
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float length(Vec3 a)
{
  return std::sqrt(dot(a, a));
}
inline Vec3 normalize(Vec3 a)
{
  float l = length(a);
  return l > 1.e-10f ? a / l : Vec3{0, 0, 1};
}
inline float saturate(float a)
{
  return std::clamp(a, 0.f, 1.f);
}
inline Vec3 saturate(Vec3 a)
{
  return {saturate(a.x), saturate(a.y), saturate(a.z)};
}
inline float mix(float a, float b, float t)
{
  return a + (b - a) * t;
}
inline Vec3 mix(Vec3 a, Vec3 b, float t)
{
  return a + (b - a) * t;
}
inline float sqr(float a)
{
  return a * a;
}
inline float p5(float a)
{
  float a2 = a * a;
  return a2 * a2 * a;
}
inline Vec3 refl(Vec3 v, Vec3 n)
{
  return n * (2.f * dot(v, n)) - v;
}
inline float luminance(Vec3 c)
{
  return dot(c, {.2126f, .7152f, .0722f});
}
inline Vec3 limitLuminance(Vec3 c, float mx)
{
  return c * std::min(1.f, mx / std::max(1.e-4f, luminance(c)));
}
inline float srgbDecode(float x)
{
  return x < .04045f ? x / 12.92f : std::pow((x + .055f) / 1.055f, 2.4f);
}
inline float srgbEncode(float x)
{
  return x < .0031308f ? 12.92f * x : 1.055f * std::pow(x, 1.f / 2.4f) - .055f;
}
inline auto makeSrgbLUT()
{
  std::array<float, 256> a{};
  for (int i = 0; i < 256; ++i)
  {
    a[i] = srgbDecode(i / 255.f);
  }
  return a;
}
inline const auto srgbLUT = makeSrgbLUT();
inline int wrap(int x, int s)
{
  return ((x % s) + s) % s;
}
// Only used after reducing coordinates to one texture period, not a general modulo.
// a range is [-1,s], even if the normalized coordinate rounds to one.
inline int wrapBounded(int a,int s){return a<0 ? a+s : (a>=s ? a-s : a);}
inline bool validTexture(const std::vector<Texture>& textures, int i)
{
  return i >= 0 && size_t(i) < textures.size() && textures[i].width > 0 &&
         textures[i].height > 0 &&
         textures[i].rgb.size() >=
             size_t(textures[i].width) * textures[i].height * 3;
}
inline Vec3 texel(const Texture& t, int x, int y, bool color)
{
  const auto* q = t.rgb.data() + (size_t(y) * t.width + x) * 3;
  if (color)
  {
    return {srgbLUT[q[0]], srgbLUT[q[1]], srgbLUT[q[2]]};
  }
  return Vec3{float(q[0]), float(q[1]), float(q[2])} / 255.f;
}
inline Vec3 sample(const Texture& t, Vec2 uv, bool color = true)
{
  const float x = (uv.x - std::floor(uv.x)) * t.width - .5f,
              y = (1.f - (uv.y - std::floor(uv.y))) * t.height - .5f;
  const int a = int(std::floor(x)), b = int(std::floor(y));
  const int x0 = wrapBounded(a, t.width), x1 = wrapBounded(a + 1, t.width),
            y0 = wrapBounded(b, t.height), y1 = wrapBounded(b + 1, t.height);
  return mix(mix(texel(t, x0, y0, color), texel(t, x1, y0, color), x - a),
             mix(texel(t, x0, y1, color), texel(t, x1, y1, color), x - a),
             y - b);
}
inline Vec3 triplanar(const Texture& t, Vec3 p, Vec3 n, float scale, bool color)
{
  Vec3 w = {sqr(sqr(n.x)), sqr(sqr(n.y)), sqr(sqr(n.z))};
  w = w / std::max(.001f, w.x + w.y + w.z);
  return sample(t, {p.y * scale, p.z * scale}, color) * w.x +
         sample(t, {p.x * scale, p.z * scale}, color) * w.y +
         sample(t, {p.x * scale, p.y * scale}, color) * w.z;
}
inline Vec3 basisT(Vec3 n)
{
  return normalize(
      cross(std::abs(n.z) < .95f ? Vec3{0, 0, 1} : Vec3{0, 1, 0}, n));
}

// Float HDR, bottom-row first PFM. World mapping matches Blender's
// equirectangular
// [-pi,pi] azimuth and the source scene's -60-degree environment rotation.
// The IBL tables store hemispheric irradiance and roughness-filtered
// reflections.
inline Vec2 envCoordinates(Vec3 d){
 return {.5f - std::atan2(d.y,d.x)/(2.f*pi),.5f + std::asin(std::clamp(d.z,-1.f,1.f))/pi};
}
inline Vec2 filteredIblCoordinates(Vec3 d){
#if AK_PBR_FAST
 float ax=std::abs(d.x), ay=std::abs(d.y);
 float hi=std::max(ax,ay), x=hi>0.f ? std::min(ax,ay)/hi : 0.f;
 float x2=x*x;
 float a=x*(.999866f+x2*(-.3302995f+x2*(.180141f+x2*(-.0851330f+x2*.0208351f))));
 if(ay>ax)a=pi*.5f-a;
 if(std::signbit(d.x))a=pi-a;
 a=std::copysign(a,d.y);
 float z=std::min(1.f,std::abs(d.z));
 // Endpoint-stable asin fit. Force exact equator.
 float lat=z==0 ? 0.f : std::copysign(pi*.5f-std::sqrt(1.f-z)*(1.5707288f+z*(-.2121144f+z*(.0742610f-z*.0187293f))),d.z);
 return {.5f-a/(2.f*pi),.5f+lat/pi};
#else
 return envCoordinates(d);
#endif
}
struct EnvImage
{
  int w = 0, h = 0;
  std::vector<Vec3> rgb;
  Vec3 uv(float u, float v) const
  {
    float x = (u - std::floor(u)) * w - .5f,
          y = std::clamp(v * h - .5f, 0.f, float(h - 1));
    int ix = int(std::floor(x)), iy = int(y);
    auto t = [&](int a, int b)
    {
      return rgb[size_t(b) * w + wrapBounded(a, w)];
    };
    return mix(mix(t(ix, iy), t(ix + 1, iy), x - ix),
               mix(t(ix, std::min(iy + 1, h - 1)),
                   t(ix + 1, std::min(iy + 1, h - 1)), x - ix),
               y - iy);
  }
  Vec3 direction(Vec3 d) const
  {
    return uv(.5f - std::atan2(d.y, d.x) / (2.f * pi),
              .5f + std::asin(std::clamp(d.z, -1.f, 1.f)) / pi);
  }
};
inline EnvImage environment, diffuseIBL;
inline std::array<EnvImage, 6> specularIBL;
inline Vec3 envRotation(Vec3 d)
{
  return {.5f * d.x + .8660254038f * d.y, -.8660254038f * d.x + .5f * d.y, d.z};
}
inline Vec3 unrotate(Vec3 d)
{
  return {.5f * d.x - .8660254038f * d.y, .8660254038f * d.x + .5f * d.y, d.z};
}
inline Vec3 analyticSky(Vec3 ray, Vec3 sunDir)
{
  float z = std::max(0.f, ray.z);
  Vec3 sky = mix({.72f, .91f, 1.0f}, {.20f, .43f, .92f}, std::sqrt(z));
  if (ray.z < 0)
  {
    sky = mix({.025f, .060f, .080f}, {.55f, .71f, .82f}, std::exp(9.f * ray.z));
  }
  if (ray.z > 0)
  {
    sky = sky + Vec3{2.3f, 1.65f, .96f} *
                    std::exp(-std::max(0.f, 1.f - dot(ray, sunDir)) * 90.f);
  }
  return sky;
}
inline Vec3 sky(Vec3 ray, Vec3 sunDir)
{
  ray = normalize(ray);
  return environment.w > 0 ? environment.direction(envRotation(ray))
                           : analyticSky(ray, sunDir);
}
inline Vec3 iblLookup(Vec3 ray)
{
  return limitLuminance(
      environment.w > 0
          ? environment.direction(ray)
          : analyticSky(unrotate(ray), {.226253f, .816477f, .531202f}),
      5.f);
}
inline Vec3 dirFromUV(float u, float v)
{
  float a = (.5f - u) * (2 * pi), b = (v - .5f) * pi, c = std::cos(b);
  return {std::cos(a) * c, std::sin(a) * c, std::sin(b)};
}
inline void generateIBL()
{
  // Cosine-distributed Hammersley-like samples for diffuse irradiance.
  // Gloss tables use reflection-lobe disks widening with roughness; unlike the
  // original Cycles sky this is a finite approximation, not path tracing.
  constexpr float golden = 2.39996322972865332f;
  auto make = [&](EnvImage& out, int w, int h, float rough, bool diffuse)
  {
    out.w = w;
    out.h = h;
    out.rgb.resize(size_t(w) * h);
    for (int y = 0; y < h; ++y)
    {
      for (int x = 0; x < w; ++x)
      {
        auto n = dirFromUV((x + .5f) / w, (y + .5f) / h), t = basisT(n),
             b = cross(n, t);
        Vec3 result{0, 0, 0};
        float weight = 0;
        const int count = diffuse ? 96 : 48;
        if (!diffuse && rough == 0)
        {
          out.rgb[size_t(y) * w + x] = iblLookup(n);
          continue;
        }
        for (int i = 0; i < count; ++i)
        {
          const float u = (i + .5f) / count, a = i * golden;
          float ct =
              diffuse
                  ? std::sqrt(1 - u)
                  : std::sqrt((1 - u) / (1 + (std::pow(rough, 4.f) - 1) * u));
          float st = std::sqrt(std::max(0.f, 1 - ct * ct));
          Vec3 d = n * ct + (t * std::cos(a) + b * std::sin(a)) * st;
          result = result + iblLookup(d);
          weight += 1;
        }
        out.rgb[size_t(y) * w + x] = result / weight;
      }
    }
  };
  make(diffuseIBL, 64, 32, 1, true);
  for (int i = 0; i < 6; ++i)
  {
    make(specularIBL[i], i == 0 ? 256 : 128, i == 0 ? 128 : 64, i / 5.f, false);
  }
}
inline bool loadSky(const std::string& filename)
{
  std::ifstream f(filename, std::ios::binary);
  std::string magic;
  int w, h;
  float scale;
  if (!(f >> magic >> w >> h >> scale) || magic != "PF" || scale >= 0 ||
      w < 1 || h < 1 || w > 16384 || h > 8192)
  {
    return false;
  }
  f.get();
  static_assert(sizeof(Vec3) == 12);
  EnvImage e;
  e.w = w;
  e.h = h;
  e.rgb.resize(size_t(w) * h);
  f.read(reinterpret_cast<char*>(e.rgb.data()), e.rgb.size() * sizeof(Vec3));
  if (!f)
  {
    return false;
  }
  for (auto& c : e.rgb)
  {
    auto safe = [](float x)
    {
      return std::isfinite(x) ? std::max(0.f, x) : 0.f;
    };
    c = {safe(c.x) * -scale, safe(c.y) * -scale, safe(c.z) * -scale};
  }
  environment = std::move(e);
  generateIBL();
  return true;
}
inline Vec3 indirectDiffuse(Vec3 n, Vec3 sunDir)
{
  if (diffuseIBL.w > 0)
  {
    auto uv=filteredIblCoordinates(envRotation(n)); return diffuseIBL.uv(uv.x,uv.y);
  }
  return mix({.09f, .12f, .14f}, {.30f, .43f, .64f}, saturate(n.z * .5f + .5f));
}
inline Vec3 indirectSpec(Vec3 r, float rough, Vec3 sunDir)
{
  if (specularIBL[0].w == 0)
  {
    return mix(analyticSky(r, sunDir), {.23f, .31f, .41f}, rough);
  }
  auto d = envRotation(r);
  float k = saturate(rough) * 5.f;
  int i = std::min(4, int(k));
  if (k < .10f)
  {
    return sky(r, sunDir);
  }
  auto uv=filteredIblCoordinates(d);
  return mix(specularIBL[i].uv(uv.x,uv.y),specularIBL[i+1].uv(uv.x,uv.y),k-i);
}

inline Vec3 fresnel(Vec3 f0, float c)
{
  return mix(f0, {1, 1, 1}, p5(1 - saturate(c)));
}
inline Vec3 fresnelRough(Vec3 f0, float c, float rough)
{
  return f0 + Vec3{std::max(1 - rough, f0.x) - f0.x,
                   std::max(1 - rough, f0.y) - f0.y,
                   std::max(1 - rough, f0.z) - f0.z} *
                  p5(1 - saturate(c));
}
inline float ggxD(float ndh, float rough)
{
  float a2 = sqr(sqr(rough));
  return a2 / (pi * sqr(ndh * ndh * (a2 - 1) + 1) + 1.e-7f);
}
inline float smithG1(float nd, float rough)
{
  float a2 = sqr(sqr(rough));
  return (2 * nd) / (nd + std::sqrt(a2 + (1 - a2) * nd * nd) + 1.e-5f);
}
inline Vec3 cookTorrance(Vec3 base, Vec3 f0, Vec3 n, Vec3 v, Vec3 l,
                         float rough, float metal, Vec3 irradiance)
{
  float ndl = saturate(dot(n,l)), ndv = saturate(dot(n,v));
  if (ndl <= 0 || ndv <= 0)
  {
    return {0, 0, 0};
  }
  Vec3 h=normalize(v+l);
  float ndh=saturate(dot(n,h)), vdh=saturate(dot(v,h));
  Vec3 f = fresnel(f0, vdh);
  float g = smithG1(ndl, rough) * smithG1(ndv, rough);
  Vec3 spec = f * (ggxD(ndh, rough) * g / (4 * ndl * ndv + 1.e-5f));
  Vec3 diffuse = base * (Vec3{1, 1, 1} - f) * ((1 - metal) / pi);
  return (diffuse + spec) * irradiance * ndl;
}
inline float noiseHash(int x, int y, int z)
{
  uint32_t s = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u +
               uint32_t(z) * 1274126177u;
  s = (s ^ (s >> 13)) * 1274126177u;
  return float((s ^ (s >> 16)) >> 8) * (1.f / 16777216.f);
}
inline float noise(Vec3 p)
{
  int x = int(std::floor(p.x)), y = int(std::floor(p.y)),
      z = int(std::floor(p.z));
  float a = p.x - x, b = p.y - y, c = p.z - z;
  a = a * a * (3 - 2 * a);
  b = b * b * (3 - 2 * b);
  c = c * c * (3 - 2 * c);
  auto layer = [&](int k)
  {
    return mix(mix(noiseHash(x, y, k), noiseHash(x + 1, y, k), a),
               mix(noiseHash(x, y + 1, k), noiseHash(x + 1, y + 1, k), a), b);
  };
  return mix(layer(z), layer(z + 1), c);
}
// Set to 0 when comparing the original unfiltered capillary-wave shader.
#ifndef AK_WATER_FOOTPRINT_FILTER
#define AK_WATER_FOOTPRINT_FILTER 1
#endif
#if AK_PBR_FAST
// Smooth periodic interpolation; defer very large phases to libm to avoid phase drift.
inline const std::array<float,1025> waveCosLut=[]{
 std::array<float,1025>a{}; for(int i=0;i<1024;i++)a[i]=float(std::cos(i*(6.2831853071795864769/1024)));
 a[1024]=a[0];return a;}();
inline float waveCos(float x){
 if(std::abs(x)>8192.f)return std::cos(x);
 float t=x*(1024.f/(2.f*pi)), k=std::floor(t); unsigned j=unsigned(int(k))&1023u;
 return mix(waveCosLut[j],waveCosLut[j+1],t-k);
}
#else
inline float waveCos(float x){return std::cos(x);}
#endif
struct WaterCache{ Vec3 reflection; float fresnel; bool valid; };
struct WaterSurface
{
  Vec3 normal;
  float roughness;
};
inline WaterSurface waterSurface(Vec3 p, Vec3 n, Vec3 v, float distance)
{
  // Approximate one projected pixel on the ocean tangent plane. .0012 rad
  // is a conservative angular pixel width for the demo's 800-1200 px view.
  // The grazing-angle factor increases the footprint as rays skim the sea.
  float footprint =
      AK_WATER_FOOTPRINT_FILTER
          ? std::min(40.f, std::max(0.f, distance) * .0012f /
                               std::max(.08f, std::abs(dot(n, v))))
          : 0.f;
  // Slow spatial phase variation breaks endless parallel lines while
  // preserving coherent wave direction. It comes from continuous low-frequency
  // value noise: no discontinuous random offsets or tiled lookup.
  float ph = AK_WATER_FOOTPRINT_FILTER
                 ? 1.9f * (noise({p.x * .019f, p.y * .019f, 4.8f}) - .5f)
                 : 0.f;
  float qh = AK_WATER_FOOTPRINT_FILTER
                 ? 2.2f * (noise({p.x * .032f, p.y * .032f, 6.2f}) - .5f)
                 : 0.f;
  struct Wave
  {
    float kx, ky, sx, sy, phase;
  };
  const Wave waves[] = {{.39f, .26f, .048f, .032f, .90f * ph},
                        {-.70f, .73f, .034f, -.036f, 1.4f * qh},
                        {1.98f, .84f, .056f, .024f, ph + qh},
                        {-3.81f, 2.50f, -.037f, .024f, 2.1f * qh - ph},
                        {9.10f, -4.20f, .021f, -.010f, 2.7f * ph},
                        {-6.10f, -10.30f, -.012f, -.023f, 3.1f * qh}};
  float sx = 0, sy = 0, variance = 0;
  for (auto& w : waves)
  {
    // Gaussian pixel-footprint approximation: attenuation of a sine wave
    // with angular spatial frequency k is exp(-0.5*(k*sigma)^2).
    // A cheap rational approximation avoids six exp() per pixel.
    float k2 = w.kx * w.kx + w.ky * w.ky;
    float t = .09f * k2 * footprint * footprint;
    float atten = 1.f / (1.f + t + t * t * .5f);
    float c = waveCos(w.kx * p.x + w.ky * p.y + w.phase) * atten;
    sx += w.sx * c;
    sy += w.sy * c;
    // Filtered-away normal variance is unresolved microfacet roughness,
    // not lost energy: transfer it into the GGX distribution.
    variance += .25f * (w.sx * w.sx + w.sy * w.sy) * (1 - atten * atten);
  }
  float originalRough = .085f + .085f * saturate(length(p) * .001f);
  // At very large footprints, displaced source geometry may itself alias;
  // gently average its steepest visible slopes as well.
  float geometricFade = .55f * saturate((footprint - .8f) / 6.f);
  Vec3 averaged = normalize(mix(n, {0, 0, 1}, geometricFade));
  variance += .035f * geometricFade * std::max(0.f, 1.f - averaged.z);
  float rough = std::sqrt(std::sqrt(sqr(sqr(originalRough)) + variance));
  rough = std::clamp(rough, .085f, .34f);
  return {normalize(averaged + Vec3{-sx, -sy, 0}), rough};
}
inline Vec3 water(Vec3 p, Vec3 n, Vec3 v, Vec3 sunDir, float vis, float hdrVis,
                  float distance, WaterCache* cache=nullptr)
{
  auto surface = waterSurface(p, n, v, distance);
  n = surface.normal;
  float nv = saturate(dot(n, v));
  float F = .02037f + .97963f * p5(1 - nv);
  float rough = surface.roughness;
  Vec3 R = refl(v, n);
  Vec3 reflection = indirectSpec(R, rough, sunDir);
  if(cache){cache->reflection=reflection;cache->fresnel=F;}
  Vec3 deep = mix({.008f, .035f, .045f}, {.014f, .066f, .088f},
                  noise({p.x * .055f, p.y * .055f, 1.f}));
  Vec3 color = reflection * F + deep * (1 - F);
  color = color +
          cookTorrance({0, 0, 0}, {.02037f, .02037f, .02037f}, n, v, sunDir,
                       rough, 0, supplementalSunEnergy) *
              vis +
          cookTorrance({0, 0, 0}, {.02037f, .02037f, .02037f}, n, v, hdrSunDir,
                       rough, 0, hdrSunEnergy) *
              hdrVis;
  return color;
}

// Optional planar reflection raster pass: replace only the Fresnel-reflected
// environment contribution, never the water body color or direct highlights.
inline Vec3 applyWaterReflection(Vec3 waterColor, Vec3 reflectedObjectRadiance,
                                 Vec3 p, Vec3 n, Vec3 eye, Vec3 sunDir,
                                 float coverage,const WaterCache* cache=nullptr)
{
  if(cache && cache->valid){
    auto c=waterColor + (limitLuminance(reflectedObjectRadiance,8.f)-cache->reflection)*(cache->fresnel*(saturate(coverage)*.9f));
    return {std::max(0.f,c.x),std::max(0.f,c.y),std::max(0.f,c.z)};
  }
  auto v = normalize(eye - p);
  auto surface = waterSurface(p, n, v, length(eye - p));
  n = surface.normal;
  const float F = .02037f + .97963f * p5(1 - saturate(dot(n, v)));
  float rough = surface.roughness;
  float weight = saturate(coverage) * .9f;
  auto old = indirectSpec(refl(v, n), rough, sunDir);
  auto c = waterColor +
           (limitLuminance(reflectedObjectRadiance, 8.f) - old) * (F * weight);
  return {std::max(0.f, c.x), std::max(0.f, c.y), std::max(0.f, c.z)};
}

inline Vec3 shade(const Material& m, const std::vector<Texture>& textures,
                  Vec3 p, Vec3 n, Vec2 uv, Vec3 eye, Vec3 sunDir,
                  float visibility, Vec3 tangent = {0, 0, 0},
                  float tangentSign = 1, float hdrVisibility = 1, WaterCache* cache=nullptr)
{
  Vec3 originalN=n,originalSun=sunDir;
  n = normalize(n);
  Vec3 v = normalize(eye - p);
  sunDir = normalize(sunDir);
  if (dot(n, v) < 0)
  {
    n = -n;
  }
  float vis = saturate(visibility);
  float hdrVis = saturate(hdrVisibility);
  if (m.flags & 1u)
  {
    if(cache){
      // Original planar correction does not face-forward or re-normalize its geometric normal.
      // Keep the reference path when that changes the input; in fast mode accept only rounding noise.
      bool sameSun=specularIBL[0].w>0 || (sunDir.x==originalSun.x && sunDir.y==originalSun.y && sunDir.z==originalSun.z);
#if AK_PBR_FAST
      Vec3 delta=n-originalN; bool sameN=dot(delta,delta)<1.e-10f;
#else
      bool sameN=n.x==originalN.x && n.y==originalN.y && n.z==originalN.z;
#endif
      cache->valid=sameSun && sameN;
    }
    return water(p, n, v, sunDir, vis, hdrVis, length(eye - p),cache);
  }
  Vec3 base = {m.baseRGBA[0], m.baseRGBA[1], m.baseRGBA[2]};
  float metallic = saturate(m.metallic),
        rough = std::clamp(m.roughness, .04f, 1.f), ao = 1;

  if (validTexture(textures, m.textureIndex))
  {
    if (m.flags & 4u)
    {
      Vec3 t = triplanar(textures[m.textureIndex], p, n, .4f, true);
      // Blender node networks blend rust in at modest weights, not
      // as replacement base color on enamel and painted vessels.
      float blend = (m.flags & runtimeKB) ? .26f : .40f;
      base = base * mix(Vec3{1, 1, 1}, t * 1.65f, blend);
    }
    else
    {
      base = sample(textures[m.textureIndex], uv, true);
    }
  }
  else if (m.flags & runtimeWeathered)
  {
    float stains = noise(p * 2.9f), chips = noise(p * 23.f);
    float weather = .87f + .15f * stains + .07f * chips;
    if (stains < .25f)
    {
      weather *= 1.08f;
    }
    base = base * weather;
  }
  if (validTexture(textures, m.roughnessIndex))
  {
    Vec3 q = (m.flags & 4u)
                 ? triplanar(textures[m.roughnessIndex], p, n, .4f, false)
                 : sample(textures[m.roughnessIndex], uv, false);
    if (m.flags & 2u)
    {
      ao = q.x;
      rough = std::clamp(q.y, .04f, 1.f);
      metallic = q.z;
    }
    else
    {
      rough = std::clamp(q.x, .04f, 1.f);
    }
  }
  if (validTexture(textures, m.normalIndex) && !(m.flags & 4u))
  {
    Vec3 t = length(tangent) > 1.e-7f ? normalize(tangent - n * dot(tangent, n))
                                      : basisT(n);
    Vec3 b = cross(n, t) * tangentSign;
    Vec3 q = sample(textures[m.normalIndex], uv, false) * 2.f - Vec3{1, 1, 1};
    if (q.z > .05f)
    {
      n = normalize(t * q.x + b * q.y + n * q.z);
    }
  }
  Vec3 f0 = mix({.04f, .04f, .04f}, base, metallic);
  float nv = saturate(dot(n, v));
  Vec3 f = fresnelRough(f0, nv, rough);
  Vec3 direct =
      cookTorrance(base, f0, n, v, sunDir, rough, metallic,
                   supplementalSunEnergy) *
          vis +
      cookTorrance(base, f0, n, v, hdrSunDir, rough, metallic, hdrSunEnergy) *
          hdrVis;
  direct = direct * .63f;  // calibrate simplified BRDF against source exposure
                           // / highlight roll-off
  // Image based lighting with rough specular and diffuse lookup.
  Vec3 ambientSky = indirectDiffuse(n, sunDir),
       ambientReflect = indirectSpec(refl(v, n), rough, sunDir);
  // The direct solar disk was removed from the angular lookup to avoid
  // double counting. Approximate low-order neutral structure bounce that
  // the probe alone cannot recover; retain a moderate cool sky cast.
  float al = luminance(ambientSky), sl = luminance(ambientReflect);
  ambientSky =
      mix(ambientSky, Vec3{al, al, al}, .52f) + Vec3{.015f, .015f, .014f};
  ambientReflect = mix(ambientReflect, Vec3{sl, sl, sl}, .45f);
  // Approximate broad reflection from neighboring pale steel/concrete surfaces.
  // A low-luminance diffuse-only environment below horizon otherwise makes
  // the dark metal strainer frame unrealistically black.
  float metalBounce = .17f * metallic * mix(.5f, 1.f, rough);
  ambientReflect = ambientReflect +
                   Vec3{metalBounce * .85f, metalBounce, metalBounce * 1.16f};
  Vec3 diffuse = ambientSky * base * (Vec3{1, 1, 1} - f) * (1 - metallic);
  Vec3 spec = ambientReflect * f * (.84f - .22f * rough);
  // Preserve the source's high contrast and cool shadows, with a small
  // approximate contact-darkening term for ambient shadowed surfaces.
  float contact = (.62f + .38f * std::max(vis, hdrVis)) * mix(.38f, 1.f, ao);
  Vec3 ambient = (diffuse * .70f + spec * .60f) * contact;
  Vec3 color = direct + ambient +
               Vec3{m.emissionRGB[0], m.emissionRGB[1], m.emissionRGB[2]} *
                   std::max(0.f, m.emissionStrength);
  // Low sea-level haze: extinction grows with camera distance and a thin
  // marine boundary layer. Hero equipment at 2–8m remains unaffected.
  float range = length(eye - p);
  float fog =
      1 - std::exp(-range * .00046f *
                   (1.f + .30f * std::exp(-std::max(0.f, p.z) * .055f)));
  Vec3 haze = {.37f, .49f, .61f};
  return mix(color, haze, fog);
}
#if AK_PBR_FAST
inline const std::array<float,4097> encodeLut=[]{
  std::array<float,4097>a{};for(int i=0;i<=4096;i++)a[i]=srgbEncode(i/4096.f);return a;}();
inline float displayEncode(float x){float k=x*4096.f;int j=std::min(4095,int(k));return mix(encodeLut[j],encodeLut[j+1],k-j);}
#else
inline float displayEncode(float x){return srgbEncode(x);}
#endif
inline Vec3 tonemap(Vec3 hdr, float exposure = 1.f)
{
  // Filmic rational curve with highlight desaturation. Not exact Blender AgX.
  Vec3 x = hdr * std::max(0.f, exposure);
  float lum = luminance(x);
  float desat = saturate((lum - .7f) * .24f);
  x = mix(x, {lum, lum, lum}, desat * .64f);
  auto aces = [](float q)
  {
    q = std::max(0.f, q);
    return saturate(q * (2.51f * q + .03f) / (q * (2.43f * q + .59f) + .14f));
  };
  return {displayEncode(aces(x.x)), displayEncode(aces(x.y)), displayEncode(aces(x.z))};
}
}  // namespace ak
