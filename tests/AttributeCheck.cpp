#include <algorithm>
#include "../example/samples/mesh/MeshScene.hpp"

#include <cmath>
#include <concepts>
#include <cstdlib>
#include <iostream>
#include <random>
#include <vector>

using namespace usoralis;
using namespace samples::mesh;
using namespace usoralis::detail;

constexpr int Width = 320, Height = 240;

static_assert(std::same_as<Vec2, glm::vec2> && std::same_as<Vec3, glm::vec3> &&
              std::same_as<Vec4, glm::vec4>);
/// @brief 補間方式の検証に用いる入力属性。
struct MixedIn
{
  USORALIS_INTERPOLATION(Perspective) Uv uv;
  USORALIS_INTERPOLATION(NoPerspective) float light;
  USORALIS_INTERPOLATION(Perspective) float extra;
  USORALIS_INTERPOLATION(Flat) uint32_t id;
};
/// @brief 検証用の補間結果の格納先。
struct CaptureUniform
{
  std::vector<MixedIn>* samples;
};
/// @brief 補間結果を検証用バッファに記録する。
Color CaptureMain(const MixedIn& in, const CaptureUniform& u)
{
  u.samples->push_back(in);
  return {1, 1, 1};
}
/// @brief 倍精度の検証用座標。
struct Point
{
  double x, y;
};
/// @brief 検証用の符号付き面積の2倍を求める。
double Area(Point a, Point b, Point p)
{
  return (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
}
/// @brief 同一スロットに衝突する三角形と通常の三角形を比較する。
void CheckVertexCache()
{
  glm::vec2 positions[129]{};
  Uv uv[129]{};
  positions[0] = {-0.8f, -0.8f};
  positions[1] = positions[64] = {0.8f, -0.8f};
  positions[2] = positions[128] = {0.0f, 0.8f};
  uv[1] = uv[64] = {1.0f, 0.0f};
  uv[2] = uv[128] = {0.5f, 1.0f};
  const Stream Streams[] = {SoA("position", positions), SoA("uv", uv)};
  const uint16_t Conflict[] = {0, 64, 128, 0, 64, 128};
  const uint16_t Normal[] = {0, 1, 2, 0, 1, 2};
  const Mesh A{Streams, Conflict, 129}, B{Streams, Normal, 129};
  const VertexUniform Vu{0.0f, 2};
  const PixelUniform Pu{1.0f};
  std::array<std::byte, 4096> workspace;
  RenderContext context{workspace};
  std::array<Color, Width * Height> aPixels{}, bPixels{};
  const BufferView TargetA{aPixels, Width, Height, Width},
      TargetB{bPixels, Width, Height, Width};
  Pipeline pipeline;
  MeshBinding aBinding, bBinding;
  if (PreparePipeline(pipeline, Vertex(Vu), PixelUv(Pu)) !=
          DrawResult::Success ||
      BindMesh(aBinding, pipeline, A) != DrawResult::Success ||
      BindMesh(bBinding, pipeline, B) != DrawResult::Success ||
      pipeline.RequiredBytes() != 67 * (sizeof(Vec4) + sizeof(Uv)) ||
      Draw(context, pipeline, aBinding, Vertex(Vu), PixelUv(Pu), TargetA) !=
          DrawResult::Success ||
      context.cacheStats.misses != 6 || context.cacheStats.hits != 0 ||
      Draw(context, pipeline, bBinding, Vertex(Vu), PixelUv(Pu), TargetB) !=
          DrawResult::Success ||
      context.cacheStats.misses != 3 || context.cacheStats.hits != 3)
  {
    std::abort();
  }
  size_t covered = 0;
  for (size_t i = 0; i < TargetA.pixels.size(); ++i)
  {
    const auto L = TargetA.pixels[i], R = TargetB.pixels[i];
    if (L.r != R.r || L.g != R.g || L.b != R.b)
    {
      std::abort();
    }
    covered += L.r != 0;
  }
  if (!covered)
  {
    std::abort();
  }
  if (Draw(context, pipeline, aBinding, Vertex(Vu), PixelLit(Pu), TargetA) !=
      DrawResult::InvalidAttribute)
  {
    std::abort();
  }
  const uint16_t Invalid[] = {0, 1, 129};
  const Mesh Bad{Streams, Invalid, 129};
  if (BindMesh(aBinding, pipeline, Bad) != DrawResult::InvalidMesh ||
      Draw(context, pipeline, aBinding, Vertex(Vu), PixelUv(Pu), TargetA) !=
          DrawResult::InvalidAttribute)
  {
    std::abort();
  }
  RenderContext small{std::span(workspace).first(1)};
  aPixels.fill({17, 23, 41});
  std::array<uint16_t, Width * Height> depthValues;
  depthValues.fill(0x1234);
  const DepthBufferView Depth{depthValues, Width, Height, Width};
  const auto Unchanged = [](Color p)
  {
    return p.r == 17 && p.g == 23 && p.b == 41;
  };
  if (Draw(small, pipeline, bBinding, Vertex(Vu), PixelUv(Pu), TargetA,
           &Depth) != DrawResult::InsufficientWorkspace ||
      !std::ranges::all_of(aPixels, Unchanged) ||
      !std::ranges::all_of(depthValues,
                           [](uint16_t value)
                           {
                             return value == 0x1234;
                           }))
  {
    std::abort();
  }
}

struct DepthVertex
{
  Vec4 clipPosition;
};

struct DepthUniform
{
  Color color;
  size_t* shaded;
};

struct DepthPixel
{
};

/// @brief クリップ座標をそのまま出力する。
DepthVertex DepthVertexMain(const DepthVertex& in, const DepthUniform&)
{
  return in;
}

/// @brief 深度通過したピクセル数を記録する。
Color DepthPixelMain(const DepthPixel&, const DepthUniform& uniform)
{
  ++*uniform.shaded;
  return uniform.color;
}

/// @brief 複数Drawで深度を共有し、隠れたピクセルのPS実行を防ぐ。
void CheckDepthDraw()
{
  const glm::vec4 Near[] = {{-0.75f, -0.75f, -0.5f, 1},
                            {0.75f, -0.75f, -0.5f, 1},
                            {0, 0.75f, -0.5f, 1}};
  const Vec4 Far[] = {
      {-0.75f, -0.75f, 0.5f, 1}, {0.75f, -0.75f, 0.5f, 1}, {0, 0.75f, 0.5f, 1}};
  const Stream NearStreams[] = {SoA("clipPosition", Near)};
  const Stream FarStreams[] = {SoA("clipPosition", Far)};
  const uint16_t Indices[] = {0, 1, 2};
  const Mesh NearMesh{NearStreams, Indices, 3};
  const Mesh FarMesh{FarStreams, Indices, 3};
  constexpr auto Vs = MakeVertexShader<DepthVertexMain>();
  constexpr auto Ps = MakePixelShader<DepthPixelMain>();
  size_t nearCount = 0, farCount = 0;
  const DepthUniform Nu{{255, 0, 0}, &nearCount};
  const DepthUniform Fu{{0, 255, 0}, &farCount};
  Pipeline pipeline, otherPipeline;
  MeshBinding nearBinding, farBinding;
  const VertexUniform Vu{0.0f, 2};
  const PixelUniform Pu{1.0f};
  if (PreparePipeline(pipeline, Vs(Nu), Ps(Nu)) != DrawResult::Success ||
      BindMesh(nearBinding, pipeline, NearMesh) != DrawResult::Success ||
      BindMesh(farBinding, pipeline, FarMesh) != DrawResult::Success ||
      PreparePipeline(otherPipeline, Vertex(Vu), PixelUv(Pu)) !=
          DrawResult::Success)
  {
    std::abort();
  }
  std::array<std::byte, 2048> workspace;
  RenderContext context{workspace};
  std::array<Color, Width * Height> aPixels{}, bPixels{};
  const BufferView TargetA{aPixels, Width, Height, Width},
      TargetB{bPixels, Width, Height, Width};
  std::array<uint16_t, Width * Height> depthValues;
  const DepthBufferView Depth{depthValues, Width, Height, Width};
  depthValues.fill(0xffffu);
  if (Draw(context, otherPipeline, nearBinding, Vertex(Vu), PixelUv(Pu),
           TargetA, &Depth) != DrawResult::InvalidAttribute ||
      Draw(context, pipeline, nearBinding, Vs(Nu), Ps(Nu), TargetA, &Depth) !=
          DrawResult::Success ||
      Draw(context, pipeline, farBinding, Vs(Fu), Ps(Fu), TargetA, &Depth) !=
          DrawResult::Success ||
      nearCount == 0 || farCount != 0)
  {
    std::abort();
  }
  const auto Covered = nearCount;
  const auto NearDepth = depthValues;
  depthValues.fill(0xffffu);
  nearCount = 0;
  if (Draw(context, pipeline, farBinding, Vs(Fu), Ps(Fu), TargetB, &Depth) !=
          DrawResult::Success ||
      Draw(context, pipeline, nearBinding, Vs(Nu), Ps(Nu), TargetB, &Depth) !=
          DrawResult::Success ||
      nearCount != Covered || farCount != Covered || depthValues != NearDepth)
  {
    std::abort();
  }
  for (size_t i = 0; i < TargetA.pixels.size(); ++i)
  {
    const auto A = TargetA.pixels[i], B = TargetB.pixels[i];
    if (A.r != B.r || A.g != B.g || A.b != B.b)
    {
      std::abort();
    }
  }
}

/// @brief 近面または遠面をまたぐ三角形を、手動でクリップした四角形と比較する。
void CheckSingleClip(float plane)
{
  const Vec4 Clip[] = {
      {0, 0.75f, 2 * plane, 1}, {-0.75f, -0.75f, 0, 1}, {0.75f, -0.75f, 0, 1}};
  const Uv Uvs[] = {{0, 1}, {0, 0}, {1, 0}};
  const float Light[] = {0, 2, 4};
  const float Extra[] = {2, 4, 6};
  const uint32_t Id[] = {31, 42, 57};
  const uint16_t Indices[] = {0, 1, 2};
  const Stream Vary[] = {SoA("uv", Uvs), SoA("light", Light),
                         SoA("extra", Extra), SoA("id", Id)};

  const Vec4 RefClip[] = {{-0.375f, 0, plane, 1},
                          {-0.75f, -0.75f, 0, 1},
                          {0.75f, -0.75f, 0, 1},
                          {0.375f, 0, plane, 1}};
  const Uv RefUvs[] = {{0, 0.5f}, {0, 0}, {1, 0}, {0.5f, 0.5f}};
  const float RefLight[] = {1, 2, 4, 2};
  const float RefExtra[] = {3, 4, 6, 4};
  const uint32_t RefId[] = {31, 31, 31, 31};
  const uint16_t RefIndices[] = {0, 1, 2, 0, 2, 3};
  const Stream RefVary[] = {SoA("uv", RefUvs), SoA("light", RefLight),
                            SoA("extra", RefExtra), SoA("id", RefId)};

  std::array<Color, Width * Height> pixels{};
  const BufferView Target{pixels, Width, Height, Width};
  std::vector<MixedIn> a, b;
  const CaptureUniform Au{&a}, Bu{&b};
  const auto RasterTarget = EraseTarget(Target);
  constexpr auto Region = FullRegion(Width, Height);
  const RasterJob Job{
      SoA("clipPosition", Clip), Vary, Indices, &Au, RasterTarget, Region};
  const RasterJob Ref{SoA("clipPosition", RefClip),
                      RefVary,
                      RefIndices,
                      &Bu,
                      RasterTarget,
                      Region};
  RasterKernel<CaptureMain>(Job);
  RasterKernel<CaptureMain>(Ref);
  if (a.empty() || a.size() != b.size())
  {
    std::abort();
  }
  for (size_t i = 0; i < a.size(); ++i)
  {
    if (a[i].id != 31 || b[i].id != 31 ||
        std::abs(a[i].uv.x - b[i].uv.x) > 0.0001f ||
        std::abs(a[i].uv.y - b[i].uv.y) > 0.0001f ||
        std::abs(a[i].light - b[i].light) > 0.0001f ||
        std::abs(a[i].extra - b[i].extra) > 0.0001f)
    {
      std::abort();
    }
  }
}

/// @brief
/// 深度範囲外と、近遠面を両方またぐ三角形を深度バッファの有無で検証する。
void CheckDepthClip()
{
  const Vec4 Clip[] = {
      {-0.75f, -0.5f, -2, 1}, {0.75f, -0.5f, 2, 1}, {0, 2.25f, 0, 3}};
  const Vec4 RefClip[] = {{-0.375f, -0.5f, -1, 1},
                          {0.375f, -0.5f, 1, 1},
                          {0.5625f, 0.1875f, 1.5f, 1.5f},
                          {0, 2.25f, 0, 3},
                          {-0.5625f, 0.1875f, -1.5f, 1.5f}};
  const Uv Uvs[] = {{0, 0}, {1, 0}, {0, 1}};
  const Uv RefUvs[] = {
      {0.25f, 0}, {0.75f, 0}, {0.75f, 0.25f}, {0, 1}, {0, 0.25f}};
  const float Light[] = {0, 4, 8};
  const float RefLight[] = {1, 3, 6, 8, 4};
  const float Extra[] = {2, 2, 2};
  const float RefExtra[] = {2, 2, 2, 2, 2};
  const uint32_t Id[] = {31, 42, 57};
  const uint32_t RefId[] = {31, 31, 31, 31, 31};
  const uint16_t Indices[] = {0, 1, 2};
  const uint16_t RefIndices[] = {0, 1, 2, 0, 2, 3, 0, 3, 4};
  const Stream Vary[] = {SoA("uv", Uvs), SoA("light", Light),
                         SoA("extra", Extra), SoA("id", Id)};
  const Stream RefVary[] = {SoA("uv", RefUvs), SoA("light", RefLight),
                            SoA("extra", RefExtra), SoA("id", RefId)};

  constexpr auto PixelCount = Width * Height;
  std::array<Color, PixelCount> pixels{}, refPixels{};
  std::array<uint16_t, PixelCount> depth{}, refDepth{};
  const BufferView Target{pixels, Width, Height, Width},
      RefTarget{refPixels, Width, Height, Width};
  const DepthBufferView Depth{depth, Width, Height, Width},
      RefDepth{refDepth, Width, Height, Width};
  const auto RasterTarget = EraseTarget(Target);
  const auto RasterRef = EraseTarget(RefTarget);
  constexpr auto Region = FullRegion(Width, Height);
  std::vector<MixedIn> a, b;
  const CaptureUniform Au{&a}, Bu{&b};
  for (const bool UseDepth : {false, true})
  {
    depth.fill(0xffffu);
    for (const float Z : {-2.0f, 2.0f})
    {
      const Vec4 Outside[] = {
          {-0.75f, -0.5f, Z, 1}, {0.75f, -0.5f, Z, 1}, {0, 0.75f, Z, 1}};
      const RasterJob Job{SoA("clipPosition", Outside),
                          Vary,
                          Indices,
                          &Au,
                          RasterTarget,
                          Region,
                          UseDepth ? &Depth : nullptr};
      RasterKernel<CaptureMain>(Job);
      if (!a.empty() || !std::ranges::all_of(depth,
                                             [](uint16_t z)
                                             {
                                               return z == 0xffffu;
                                             }))
      {
        std::cerr << "outside depth clip: z=" << Z << ", depth=" << UseDepth
                  << '\n';
        std::abort();
      }
    }

    pixels.fill({});
    refPixels.fill({});
    refDepth.fill(0xffffu);
    const RasterJob Job{
        SoA("clipPosition", Clip),  Vary, Indices, &Au, RasterTarget, Region,
        UseDepth ? &Depth : nullptr};
    const RasterJob Ref{SoA("clipPosition", RefClip),
                        RefVary,
                        RefIndices,
                        &Bu,
                        RasterRef,
                        Region,
                        UseDepth ? &RefDepth : nullptr};
    RasterKernel<CaptureMain>(Job);
    RasterKernel<CaptureMain>(Ref);
    if (a.empty() || a.size() != b.size())
    {
      std::cerr << "depth clip coverage: " << a.size() << " != " << b.size()
                << ", depth=" << UseDepth << '\n';
      std::abort();
    }
    for (size_t i = 0; i < PixelCount; ++i)
    {
      if (pixels[i].r != refPixels[i].r ||
          std::abs(static_cast<int>(depth[i]) - refDepth[i]) > 1)
      {
        std::abort();
      }
    }
    for (size_t i = 0; i < a.size(); ++i)
    {
      if (a[i].id != 31 || b[i].id != 31 ||
          std::abs(a[i].uv.x - b[i].uv.x) > 0.0001f ||
          std::abs(a[i].uv.y - b[i].uv.y) > 0.0001f ||
          std::abs(a[i].light - b[i].light) > 0.0001f ||
          std::abs(a[i].extra - b[i].extra) > 0.0001f)
      {
        std::abort();
      }
    }
    a.clear();
    b.clear();
  }
}

/// @brief 実行入口。
int main()
{
  CheckVertexCache();
  CheckDepthDraw();
  CheckSingleClip(-1);
  CheckSingleClip(1);
  CheckDepthClip();
  // LESS、遠面クリア値、範囲外の深度を検証する。
  uint16_t depth = 0xffffu;
  if (!TestDepth(&depth, 0.5f) || TestDepth(&depth, 0.5f) ||
      TestDepth(&depth, 0.75f) || !TestDepth(&depth, -0.5f) ||
      TestDepth(&depth, -1.1f) || TestDepth(&depth, 1.1f) || depth != 16384u)
  {
    std::abort();
  }
  // 検証結果を再現できるよう、乱数のシードを固定する。
  std::mt19937 rng(42);  // NOLINT(bugprone-random-generator-seed)
  std::uniform_real_distribution<float> xy(-100, 400), wd(.3f, 4.f),
      attr(-2, 2);
  size_t total = 0, triangles = 0;
  double maxError[4]{};
  std::array<Color, Width * Height> pixels{};
  const BufferView Target{pixels, Width, Height, Width};
  std::vector<MixedIn> samples;
  const CaptureUniform Uniform{&samples};
  const uint16_t Indices[] = {0, 1, 2};
  for (int test = 0; test < 300; ++test)
  {
    Vec4 clip[3];
    Uv uv[3];
    float light[3], extra[3];
    uint32_t id[] = {31, 42, 57};
    std::array<Vec2, 3> screen;
    std::array<float, 3> invW;
    std::array<Point, 3> p;
    for (int i = 0; i < 3; ++i)
    {
      const float X = xy(rng), Y = xy(rng), W = wd(rng);
      clip[i] = {(X / 160 - 1) * W, (1 - Y / 120) * W, 0, W};
      invW[i] = 1.f / clip[i].w;
      screen[i] = {(clip[i].x * invW[i] + 1) * 160,
                   (1 - clip[i].y * invW[i]) * 120};
      p[i] = {screen[i].x, screen[i].y};
      uv[i] = {attr(rng), attr(rng)};
      light[i] = attr(rng);
      extra[i] = attr(rng);
    }
    const double TriangleArea = Area(p[0], p[1], p[2]);
    // 極端な退化近傍はカバレッジの量子化と透視除算の不安定性を分離するため除外。
    if (std::abs(TriangleArea) < 100)
    {
      continue;
    }
    CoverageSetup coverage;
    if (!SetupCoverage(screen, {0, Width, 0, Height}, coverage))
    {
      std::abort();
    }
    const Stream Vary[] = {SoA("uv", uv), SoA("light", light),
                           SoA("extra", extra), SoA("id", id)};
    const auto RasterTarget = EraseTarget(Target);
    constexpr auto Region = FullRegion(Width, Height);
    const RasterJob Job{SoA("clipPosition", clip),
                        Vary,
                        Indices,
                        &Uniform,
                        RasterTarget,
                        Region};
    samples.clear();
    RasterKernel<CaptureMain>(Job);
    size_t k = 0;
    WalkScanline2(
        coverage,
        [&](int y, int l, int r)
        {
          for (int x = l; x < r; ++x)
          {
            if (k >= samples.size())
            {
              std::abort();
            }
            const Point Q{x + .5, y + .5};
            double b[] = {Area(p[1], p[2], Q) / TriangleArea,
                          Area(p[2], p[0], Q) / TriangleArea,
                          Area(p[0], p[1], Q) / TriangleArea};
            double denom = 0;
            for (int i = 0; i < 3; ++i)
            {
              denom += b[i] * invW[i];
            }
            double expected[4]{};
            for (int i = 0; i < 3; ++i)
            {
              const double H = b[i] * invW[i] / denom;
              expected[0] += uv[i].x * H;
              expected[1] += uv[i].y * H;
              expected[2] += light[i] * b[i];
              expected[3] += extra[i] * H;
            }
            const auto S = samples[k++];
            double actual[] = {S.uv.x, S.uv.y, S.light, S.extra};
            for (int i = 0; i < 4; ++i)
            {
              double e = std::abs(actual[i] - expected[i]);
              maxError[i] = std::max(maxError[i], e);
              if (!std::isfinite(e) || e > 0.002 * (1 + std::abs(expected[i])))
              {
                std::abort();
              }
            }
            if (S.id != 31)
            {
              std::abort();
            }
          }
        });
    if (k != samples.size())
    {
      std::abort();
    }
    total += k;
    ++triangles;
  }
  std::cout << "mixed triangles=" << triangles << " samples=" << total
            << " max abs error (u,v,linear,extra)=";
  for (auto e : maxError)
  {
    std::cout << e << ' ';
  }
  std::cout << "\n";
}
