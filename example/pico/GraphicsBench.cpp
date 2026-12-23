#include "Benchmark.hpp"
#include "Bunny.hpp"
#include "BunnyScene.hpp"
#include "Scene.hpp"

#include <cmath>

namespace usoralis::example::bench
{
namespace
{

/// @brief Pico用PSの末尾でRGB565にパックする。
template <auto Main>
struct Pack565;

template <class In, class U, Color (*Main)(const In&, const U&)>
struct Pack565<Main>
{
  static Rgb565 Shade(const In& in, const U& uniform)
  {
    return Rgb565{Main(in, uniform)};
  }
};

struct Empty
{
};

Color Unlit(const Empty&, const PixelUniform&)
{
  return {230, 160, 60};
}

struct TriOut
{
  Vec4 clipPosition;
  float a;
  Uv uv;
  glm::vec4 b, c;
};

TriOut TriVertex(const VertexIn& in, const VertexUniform&)
{
  const float W = 1 + in.uv.y * 0.5f;
  return {{in.position.x * W, in.position.y * W, 0, W},
          in.uv.x,
          in.uv,
          glm::vec4(in.uv.x, in.uv.y, 0.5f, 0.25f),
          glm::vec4(in.uv.y, in.uv.x, 0.25f, 0.5f)};
}

struct FlatIn
{
  USORALIS_INTERPOLATION(Flat) float a;
};
struct LinearIn
{
  USORALIS_INTERPOLATION(NoPerspective) float a;
};
struct PerspectiveIn
{
  USORALIS_INTERPOLATION(Perspective) float a;
};
struct FourIn
{
  USORALIS_INTERPOLATION(Perspective) glm::vec4 b;
};
struct EightIn
{
  USORALIS_INTERPOLATION(Perspective) glm::vec4 b, c;
};

Color Gray(float x)
{
  const auto Level = static_cast<uint8_t>(std::clamp(x, 0.0f, 1.0f) * 255);
  return {Level, Level, Level};
}

Color FlatColor(const FlatIn& in, const PixelUniform&)
{
  return Gray(in.a);
}
Color LinearColor(const LinearIn& in, const PixelUniform&)
{
  return Gray(in.a);
}
Color PerspectiveColor(const PerspectiveIn& in, const PixelUniform&)
{
  return Gray(in.a);
}
Color FourColor(const FourIn& in, const PixelUniform&)
{
  return Gray(glm::dot(in.b, glm::vec4(0.25f)));
}
Color EightColor(const EightIn& in, const PixelUniform&)
{
  return Gray(glm::dot(in.b + in.c, glm::vec4(0.125f)));
}

constexpr auto TriVs = MakeVertexShader<TriVertex>();
constexpr auto Uv565Ps = MakePixelShader<Pack565<UvMain>::Shade>();
constexpr auto UnlitPs = MakePixelShader<Pack565<Unlit>::Shade>();
constexpr auto FlatPs = MakePixelShader<Pack565<FlatColor>::Shade>();
constexpr auto LinearPs = MakePixelShader<Pack565<LinearColor>::Shade>();
constexpr auto PerspectivePs =
    MakePixelShader<Pack565<PerspectiveColor>::Shade>();
constexpr auto FourPs = MakePixelShader<Pack565<FourColor>::Shade>();
constexpr auto EightPs = MakePixelShader<Pack565<EightColor>::Shade>();
constexpr int UvShader = 4;
constexpr unsigned UniqueTriangles = 256;
RenderStorage<8192, 16> renderStorage;
RenderContext renderContext = renderStorage.Context();
Pipeline bunnyPipeline;
MeshBinding bunnyBinding;
const uint16_t* bunnyIndices = nullptr;
int bunnyShader = -1;

Vec2 ToNdc(float x, float y)
{
  return {2 * x / pico::Display::Width - 1, 1 - 2 * y / pico::Display::Height};
}

/// @brief 着色せず被覆数だけを数える。測定ループの外で一度だけ使う。
struct CoverageCount
{
  uint64_t& pixels;
};

void CountCoverage(const ScreenTriangle<Empty>& tri,
                   const RasterContext<Rgb565, CoverageCount>& ctx)
{
  tri.ForEachSpan(ctx.bounds,
                  [&](int, int left, int right)
                  {
                    ctx.uniform.pixels += static_cast<uint64_t>(right - left);
                  });
}

void TriangleCase(pico::Display& display, DisplayTarget target,
                  const char* name, int parameter, unsigned count, float width,
                  float height, int shape, int shader, bool customUv = false)
{
  if (!fullMode)
  {
    const std::string_view Test(name);
    if ((Test == "triangle_size" && parameter != 32 && parameter != 240) ||
        (Test == "triangle_count" && parameter != 256 && parameter != 4096) ||
        (Test == "constant_area" && parameter != 64) ||
        (Test == "overdraw" && parameter != 16) ||
        (Test == "raster_stress" && parameter > 1) ||
        (Test == "interpolation" && parameter != 0 && parameter != 3 &&
         parameter != 6))
    {
      return;
    }
  }
  if (stopRequested || (!fullMode && time_us_64() >= benchmarkDeadline))
  {
    skippedCases += 2;
    return;
  }
  // 大量三角形でもメモリが不足しないよう、256組を上限としてインデックスを再利用する。
  static Vec2 positions[UniqueTriangles * 3];
  static Uv uvs[UniqueTriangles * 3];
  static std::array<uint16_t, 4096 * 3> indices;
  if (count > indices.size() / 3)
  {
    ++skippedCases;
    return;
  }
  const unsigned Unique = std::min(count, UniqueTriangles);
  const unsigned Grid = static_cast<unsigned>(std::ceil(std::sqrt(Unique)));
  uint64_t covered = 0;
  for (unsigned i = 0; i < Unique; ++i)
  {
    float x = (i % Grid + 0.5f) * pico::Display::Width / Grid;
    float y = (i / Grid + 0.5f) * pico::Display::Height / Grid;
    if (shape == 1)
    {
      x = pico::Display::Width * 0.5f;
      y = pico::Display::Height * 0.5f;
    }
    if (shape == 2)
    {
      x = 0;
    }
    std::array<Vec2, 3> screen{{{x - width / 2, y - height / 2},
                                {x + width / 2, y - height / 2},
                                {x - width / 2, y + height / 2}}};
    if (shape == 3)
    {
      screen[2] = screen[1];
    }
    for (unsigned j = 0; j < 3; ++j)
    {
      positions[i * 3 + j] = ToNdc(screen[j].x, screen[j].y);
    }
    uvs[i * 3] = {0, 0};
    uvs[i * 3 + 1] = {1, 0};
    uvs[i * 3 + 2] = {0, 1};
  }
  for (unsigned i = 0; i < count * 3; ++i)
  {
    indices[i] = static_cast<uint16_t>(i % (Unique * 3));
  }
  Stream streams[] = {SoA("position", positions), SoA("uv", uvs)};
  const Mesh mesh{streams, std::span(indices.data(), count * 3), Unique * 3};
  const VertexUniform Vu{0, 2};
  const PixelUniform Pu{1};
  const BoundPixelShader<Rgb565> Shaders[] = {
      UnlitPs(Pu), FlatPs(Pu), LinearPs(Pu), PerspectivePs(Pu),
      Uv565Ps(Pu), FourPs(Pu), EightPs(Pu)};
  const auto Vs = shader == UvShader ? Vertex(Vu) : TriVs(Vu);
  const auto Stage = customUv ? MakeTriangleRasterizer<RasterUv<Rgb565>>()(Pu)
                              : Shaders[shader];
  const CoverageCount Counter{covered};
  const auto CountStage = MakeTriangleRasterizer<CountCoverage>()(Counter);
  Pipeline pipeline;
  MeshBinding binding;
  if (PreparePipeline(pipeline, Vs, CountStage) != DrawResult::Success ||
      BindMesh(binding, pipeline, mesh) != DrawResult::Success ||
      Draw(renderContext, pipeline, binding, Vs, CountStage, target) !=
          DrawResult::Success)
  {
    panic("coverage count failed");
  }
  if (PreparePipeline(pipeline, Vs, Stage) != DrawResult::Success ||
      BindMesh(binding, pipeline, mesh) != DrawResult::Success)
  {
    ++skippedCases;
    return;
  }
  auto render = [&](DisplayTarget buffer)
  {
    std::ranges::fill(buffer.pixels, Rgb565{10, 15, 24});
    if (Draw(renderContext, pipeline, binding, Vs, Stage, buffer) !=
        DrawResult::Success)
    {
      panic("triangle draw failed");
    }
  };
  auto draw = [&]
  {
    render(target);
  };
  printf("BENCH_GEOMETRY,%s,%d,%u,%u,%llu\n", name, parameter, count,
         Unique * 3, static_cast<unsigned long long>(covered));
  draw();
  display.Present(DisplayPixels(target));
  Measure(name, parameter, "triangles", count, draw, covered, Unique * 3, 1);
  bool swap = false;
  Measure(
      name, parameter, "frames", 1,
      [&]
      {
        auto buffer = swap ? SecondaryTarget() : target;
        render(buffer);
        display.Submit(DisplayPixels(buffer));
        swap = !swap;
      },
      covered, Unique * 3, 1, 30, &display);
}

Color BunnyUnlit(const Empty&, const BunnyPixelUniform&)
{
  return {230, 213, 184};
}

Color BunnyPhong(const BunnyPixelIn& in, const BunnyPixelUniform& u)
{
  const auto N = glm::normalize(in.normal);
  const auto H = glm::normalize(u.lightDirection + glm::vec3(0, 0, 1));
  const float Diffuse = std::max(glm::dot(N, u.lightDirection), 0.0f);
  const float Specular = std::pow(std::max(glm::dot(N, H), 0.0f), 16.0f);
  return Gray(0.12f + 0.65f * Diffuse + 0.45f * Specular);
}

Color BunnyPbr(const BunnyPixelIn& in, const BunnyPixelUniform& u)
{
  const auto N = glm::normalize(in.normal);
  const glm::vec3 V(0, 0, 1);
  const auto H = glm::normalize(V + u.lightDirection);
  const float Nl = std::max(glm::dot(N, u.lightDirection), 0.0f);
  const float Nv = std::max(glm::dot(N, V), 0.001f);
  const float Nh = std::max(glm::dot(N, H), 0.0f);
  const float Vh = std::max(glm::dot(V, H), 0.0f);
  constexpr float Alpha2 = 0.0625f;
  const float Denom = Nh * Nh * (Alpha2 - 1) + 1;
  const float D = Alpha2 / (3.14159265f * Denom * Denom);
  const float G = Nl / (Nl * 0.875f + 0.125f) * Nv / (Nv * 0.875f + 0.125f);
  const float F = 0.04f + 0.96f * std::pow(1 - Vh, 5.0f);
  return Gray(0.04f +
              Nl * (0.6f / 3.14159265f + D * G * F / (4 * Nv * Nl + 0.001f)));
}

Color BunnyMatcap(const BunnyPixelIn& in, const BunnyPixelUniform&)
{
  // テクスチャを使わない手続き的なMatCap風の比較用シェーダー。
  const auto N = glm::normalize(in.normal);
  return {
      static_cast<uint8_t>(std::clamp(N.x * 0.5f + 0.5f, 0.0f, 1.0f) * 255),
      static_cast<uint8_t>(std::clamp(N.y * 0.5f + 0.5f, 0.0f, 1.0f) * 255),
      static_cast<uint8_t>(std::clamp(N.z * 0.5f + 0.5f, 0.0f, 1.0f) * 255)};
}

struct VertexLitOut
{
  Vec4 clipPosition;
  float light;
};
struct VertexLitIn
{
  USORALIS_INTERPOLATION(Perspective) float light;
};

template <bool Phong>
VertexLitOut BunnyVertexLit(const BunnyVertexIn& in,
                            const BunnyVertexUniform& uniform)
{
  const auto Out = BunnyVertexMain(in, uniform);
  const auto N = glm::normalize(Out.normal);
  const auto L = glm::normalize(glm::vec3(-0.45f, 0.75f, 1.0f));
  float light = 0.18f + 0.82f * std::max(glm::dot(N, L), 0.0f);
  if constexpr (Phong)
  {
    const auto H = glm::normalize(L + glm::vec3(0, 0, 1));
    light = 0.12f + 0.65f * std::max(glm::dot(N, L), 0.0f) +
            0.45f * std::pow(std::max(glm::dot(N, H), 0.0f), 16.0f);
  }
  return {Out.clipPosition, light};
}

Color BunnyVertexColor(const VertexLitIn& in, const BunnyPixelUniform&)
{
  return Gray(in.light);
}

constexpr auto BunnyLambertPs =
    MakePixelShader<Pack565<BunnyPixelMain>::Shade>();
constexpr auto BunnyUnlitPs = MakePixelShader<Pack565<BunnyUnlit>::Shade>();
constexpr auto BunnyPhongPs = MakePixelShader<Pack565<BunnyPhong>::Shade>();
constexpr auto BunnyPbrPs = MakePixelShader<Pack565<BunnyPbr>::Shade>();
constexpr auto BunnyMatcapPs = MakePixelShader<Pack565<BunnyMatcap>::Shade>();
constexpr auto BunnyVertexLambertVs = MakeVertexShader<BunnyVertexLit<false>>();
constexpr auto BunnyVertexPhongVs = MakeVertexShader<BunnyVertexLit<true>>();
constexpr auto BunnyVertexPs =
    MakePixelShader<Pack565<BunnyVertexColor>::Shade>();

template <size_t V, size_t I>
void DrawBunny(DisplayTarget target, float angle, int shader,
               const glm::vec3 (&positions)[V], const glm::vec3 (&normals)[V],
               const uint16_t (&indices)[I], float pitch = 0,
               float distance = 3.6f, float offsetX = 0)
{
  std::ranges::fill(target.pixels, Rgb565{24, 32, 44});
  const auto depth = BenchmarkDepth();
  std::ranges::fill(depth.pixels, uint16_t{0xffff});
  RenderBunnyScene(
      angle, positions, normals, indices,
      static_cast<float>(target.width) / static_cast<float>(target.height),
      [&](const Mesh& mesh, const BunnyVertexUniform& vu,
          const BunnyPixelUniform& pu)
      {
        constexpr auto Vertex = MakeVertexShader<BunnyVertexMain>();
        auto vs = Vertex(vu);
        auto ps = BunnyLambertPs(pu);
        switch (shader)
        {
          case 0:
            ps = BunnyUnlitPs(pu);
            break;
          case 1:
            vs = BunnyVertexLambertVs(vu);
            ps = BunnyVertexPs(pu);
            break;
          case 3:
            vs = BunnyVertexPhongVs(vu);
            ps = BunnyVertexPs(pu);
            break;
          case 4:
            ps = BunnyPhongPs(pu);
            break;
          case 5:
            ps = BunnyPbrPs(pu);
            break;
          case 6:
            ps = BunnyMatcapPs(pu);
            break;
          default:
            break;
        }
        // LOD・シェーダーの変更時だけIndexを検証して再リンクする。
        if (bunnyIndices != indices || bunnyShader != shader)
        {
          if (bunnyShader != shader &&
              PreparePipeline(bunnyPipeline, vs, ps) != DrawResult::Success)
          {
            panic("bunny pipeline link failed");
          }
          if (BindMesh(bunnyBinding, bunnyPipeline, mesh) !=
              DrawResult::Success)
          {
            panic("bunny mesh link failed");
          }
          bunnyIndices = indices;
          bunnyShader = shader;
        }
        if (Draw(renderContext, bunnyPipeline, bunnyBinding, vs, ps, target,
                 &depth) != DrawResult::Success)
        {
          panic("bunny draw failed");
        }
      },
      pitch, distance, offsetX);
}

template <size_t V, size_t I>
void BunnyCase(pico::Display& display, DisplayTarget target, const char* name,
               int parameter, bool rotate, int shader,
               const glm::vec3 (&positions)[V], const glm::vec3 (&normals)[V],
               const uint16_t (&indices)[I])
{
  if (!fullMode &&
      ((std::string_view(name) == "bunny_fixed" && parameter != 3) ||
       (std::string_view(name) == "bunny_shader") ||
       (rotate && shader != 0 && shader != 2 && shader != 5)))
  {
    return;
  }
  if (stopRequested || (!fullMode && time_us_64() >= benchmarkDeadline))
  {
    skippedCases += 2;
    return;
  }
  // 10度刻みの36視点を1周期とし、最低1周期を測定する。
  const unsigned Cycle = rotate ? 36 : 1;
  unsigned frame = 0;
  bool swap = false;
  auto draw = [&](bool present)
  {
    auto buffer = present && swap ? SecondaryTarget() : target;
    DrawBunny(buffer, rotate ? (frame % Cycle) * 10.0f : 0.0f, shader,
              positions, normals, indices);
    ++frame;
    if (present)
    {
      display.Submit(DisplayPixels(buffer));
      swap = !swap;
    }
  };
  Measure(
      name, parameter, "triangles", I / 3,
      [&]
      {
        draw(false);
      },
      0, V, 1, rotate ? 36 : 30, nullptr, Cycle);
  const auto Stats = LastCacheStats();
  printf("BENCH_CACHE,%s,%d,%u,%u\n", name, parameter,
         static_cast<unsigned>(Stats.hits),
         static_cast<unsigned>(Stats.misses));
  frame = 0;
  Measure(
      name, parameter, "frames", 1,
      [&]
      {
        draw(true);
      },
      0, V, 1, rotate ? 36 : 30, &display, Cycle);
}

}  // namespace

VertexCacheStats LastCacheStats()
{
  return renderContext.cacheStats;
}

void RunGraphics(pico::Display& display, DisplayTarget target)
{
  for (int size : {4, 8, 16, 32, 64, 128, 240})
  {
    TriangleCase(display, target, "triangle_size", size, 1, size, size, 0, 0);
  }
  for (int count : {1, 16, 64, 256, 1024, 4096})
  {
    TriangleCase(display, target, "triangle_count", count, count, 8, 8, 0, 0);
  }
  for (int count : {1, 4, 16, 64, 256})
  {
    const float Side = 128 / std::sqrt(static_cast<float>(count));
    TriangleCase(display, target, "constant_area", count, count, Side, Side, 0,
                 0);
  }
  for (int count : {1, 2, 4, 8, 16})
  {
    TriangleCase(display, target, "overdraw", count, count, 120, 120, 1, 0);
  }
  TriangleCase(display, target, "raster_stress", 0, 64, 64, 1, 0, 0);
  TriangleCase(display, target, "raster_stress", 1, 64, 1, 64, 0, 0);
  TriangleCase(display, target, "raster_stress", 2, 64, 32, 32, 2, 0);
  TriangleCase(display, target, "raster_stress", 3, 64, 32, 32, 3, 0);
  for (int shader = 0; shader < 7; ++shader)
  {
    TriangleCase(display, target, "interpolation", shader, 16, 40, 40, 0,
                 shader);
  }
  // 同じVS・UV・形状・色で、通常PSと独自走査を比較する。
  TriangleCase(display, target, "rasterizer_uv", 0, 16, 40, 40, 0, UvShader);
  TriangleCase(display, target, "rasterizer_uv", 1, 16, 40, 40, 0, UvShader,
               true);
  BunnyCase(display, target, "bunny_fixed", 0, false, 2, bunny::Positions,
            bunny::Normals, bunny::Indices);
  BunnyCase(display, target, "bunny_fixed", 1, false, 2, bunny::lod1::Positions,
            bunny::lod1::Normals, bunny::lod1::Indices);
  BunnyCase(display, target, "bunny_fixed", 2, false, 2, bunny::lod2::Positions,
            bunny::lod2::Normals, bunny::lod2::Indices);
  BunnyCase(display, target, "bunny_fixed", 3, false, 2, bunny::lod3::Positions,
            bunny::lod3::Normals, bunny::lod3::Indices);
  BunnyCase(display, target, "bunny_fixed", 4, false, 2, bunny::lod4::Positions,
            bunny::lod4::Normals, bunny::lod4::Indices);
  BunnyCase(display, target, "bunny_fixed", 5, false, 2, bunny::lod5::Positions,
            bunny::lod5::Normals, bunny::lod5::Indices);
  for (int shader = 0; shader < 7; ++shader)
  {
    BunnyCase(display, target, "bunny_shader", shader, false, shader,
              bunny::lod3::Positions, bunny::lod3::Normals,
              bunny::lod3::Indices);
    BunnyCase(display, target, "bunny_rotation", shader, true, shader,
              bunny::lod3::Positions, bunny::lod3::Normals,
              bunny::lod3::Indices);
  }
}

void DrawDemo(DisplayTarget target, float yaw, float pitch, float distance,
              float offsetX, int shader, int lod)
{
  switch (lod)
  {
    case 0:
      DrawBunny(target, yaw, shader, bunny::Positions, bunny::Normals,
                bunny::Indices, pitch, distance, offsetX);
      break;
    case 1:
      DrawBunny(target, yaw, shader, bunny::lod1::Positions,
                bunny::lod1::Normals, bunny::lod1::Indices, pitch, distance,
                offsetX);
      break;
    case 2:
      DrawBunny(target, yaw, shader, bunny::lod2::Positions,
                bunny::lod2::Normals, bunny::lod2::Indices, pitch, distance,
                offsetX);
      break;
    case 4:
      DrawBunny(target, yaw, shader, bunny::lod4::Positions,
                bunny::lod4::Normals, bunny::lod4::Indices, pitch, distance,
                offsetX);
      break;
    case 5:
      DrawBunny(target, yaw, shader, bunny::lod5::Positions,
                bunny::lod5::Normals, bunny::lod5::Indices, pitch, distance,
                offsetX);
      break;
    default:
      DrawBunny(target, yaw, shader, bunny::lod3::Positions,
                bunny::lod3::Normals, bunny::lod3::Indices, pitch, distance,
                offsetX);
      break;
  }
}

}  // namespace usoralis::example::bench
