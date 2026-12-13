#include "../example/common/Scene.hpp"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <random>
#include <vector>

using namespace usoralis;
using namespace usoralis::example;
using namespace usoralis::detail;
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
  Vec2 positions[129]{};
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
  Framebuffer a, b;
  Pipeline pipeline;
  if (PreparePipeline(pipeline, A, Vertex(Vu), PixelUv(Pu)) !=
          DrawResult::Success ||
      pipeline.RequiredBytes() != 67 * (sizeof(Vec4) + sizeof(Uv)) ||
      Draw(context, pipeline, Vertex(Vu), PixelUv(Pu), a) !=
          DrawResult::Success ||
      context.cacheStats.misses != 6 || context.cacheStats.hits != 0 ||
      Draw(context, B, Vertex(Vu), PixelUv(Pu), b) != DrawResult::Success ||
      context.cacheStats.misses != 3 || context.cacheStats.hits != 3)
  {
    std::abort();
  }
  size_t covered = 0;
  for (size_t i = 0; i < a.pixels.size(); ++i)
  {
    const auto L = a.pixels[i], R = b.pixels[i];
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
  if (Draw(context, pipeline, Vertex(Vu), PixelLit(Pu), a) !=
      DrawResult::InvalidAttribute)
  {
    std::abort();
  }
  const uint16_t Invalid[] = {0, 1, 129};
  const Mesh Bad{Streams, Invalid, 129};
  if (PreparePipeline(pipeline, Bad, Vertex(Vu), PixelUv(Pu)) !=
          DrawResult::InvalidMesh ||
      Draw(context, pipeline, Vertex(Vu), PixelUv(Pu), a) !=
          DrawResult::InvalidAttribute)
  {
    std::abort();
  }
  RenderContext small{std::span(workspace).first(1)};
  if (Draw(small, A, Vertex(Vu), PixelUv(Pu), a) !=
      DrawResult::InsufficientWorkspace)
  {
    std::abort();
  }
}

/// @brief 実行入口。
int main()
{
  CheckVertexCache();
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
  Framebuffer fb;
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
    if (!SetupCoverage(screen, coverage))
    {
      std::abort();
    }
    const Stream Vary[] = {SoA("uv", uv), SoA("light", light),
                           SoA("extra", extra), SoA("id", id)};
    const RasterJob Job{SoA("clipPosition", clip), Vary, Indices, &Uniform, fb};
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
