#include <usoralis/Renderer.hpp>

#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <source_location>

using namespace usoralis;

namespace
{
constexpr int Width = 13, Height = 11;
constexpr size_t ColorStride = Width + 3, DepthStride = Width + 5;
constexpr Viewport View{-2, 2, 15, 8};
constexpr uint16_t ClearDepth = 0xffff, WrittenDepth = 0x1234;

/// @brief Releaseでも無効にならない、失敗箇所付きの検証。
void Require(bool condition,
             std::source_location where = std::source_location::current())
{
  if (!condition)
  {
    std::fprintf(stderr, "triangle rasterizer check failed at line %u\n",
                 where.line());
    std::abort();
  }
}

struct Vertex
{
  Vec4 clipPosition;
  float light;
  unsigned id;
};

struct Plain
{
  USORALIS_INTERPOLATION(Flat) unsigned id;
  float light;
};

struct Differential
{
  USORALIS_INTERPOLATION(Flat) unsigned id;
  Gradient<float> light;
};

struct Pixel
{
  unsigned id;
  float value, dx, dy;
};

struct Uniform
{
  int* callbacks;
  bool writeDepth;
};

/// @brief 入力座標をそのまま投影に使う。
Vertex Transform(const Vertex& v, const Uniform&)
{
  return v;
}

/// @brief 通常PSを参照出力として使う。
template <class In>
Pixel Shade(const In& in, const Uniform&)
{
  if constexpr (std::same_as<In, Differential>)
  {
    return {in.id, in.light.value, in.light.dx, in.light.dy};
  }
  else
  {
    return {in.id, in.light, 0, 0};
  }
}

/// @brief カラーと深度を別々のストライドで処理する独自ラスタライザー。
template <class In>
void Raster(const ScreenTriangle<In>& tri,
            const RasterContext<Pixel, Uniform>& ctx)
{
  ++*ctx.uniform.callbacks;
  Require(ctx.bounds.x0 == 0 && ctx.bounds.x1 == Width &&
          ctx.bounds.y0 == View.y && ctx.bounds.y1 == View.y + View.height);
  Require(ctx.depthState.compare == DepthCompare::Always &&
          ctx.depthState.write == ctx.uniform.writeDepth);
  for (size_t i = 0; i < tri.screen.size(); ++i)
  {
    Require(std::isfinite(tri.screen[i].x) && std::isfinite(tri.screen[i].y) &&
            tri.invW[i] > 0 && std::abs(tri.ndcZ[i]) <= 1.000001f);
  }
  const auto Sample = tri.MakeInterpolator();
  tri.ForEachSpan(
      ctx.bounds,
      [&](int y, int x0, int x1)
      {
        Require(y >= ctx.bounds.y0 && y < ctx.bounds.y1 &&
                x0 >= ctx.bounds.x0 && x0 < x1 && x1 <= ctx.bounds.x1);
        for (int x = x0; x < x1; ++x)
        {
          ctx.target.pixels[y * ctx.target.stride + x] =
              Shade(Sample(x, y), ctx.uniform);
          if (ctx.depth && ctx.depthState.write)
          {
            // 標準の深度処理が上書きせず、利用側が出力を所有することを確認。
            ctx.depth->pixels[y * ctx.depth->stride + x] = WrittenDepth;
          }
        }
      });
}

/// @brief
/// 同じパイプラインで異なるメッシュを描き、近遠面をまたぐ場合も標準PSと比較。
template <class In>
void Check()
{
  int callbacks = 0;
  Uniform uniform{&callbacks, true};
  const auto Vs = MakeVertexShader<Transform>()(uniform);
  const auto Ps = MakePixelShader<Shade<In>>()(uniform);
  const auto Custom = MakeTriangleRasterizer<Raster<In>>()(uniform);
  Pipeline customPipeline, referencePipeline;
  Require(PreparePipeline(customPipeline, Vs, Custom) == DrawResult::Success);
  Require(PreparePipeline(referencePipeline, Vs, Ps) == DrawResult::Success);
  RenderStorage<4096, alignof(std::max_align_t)> storage;
  auto renderer = storage.Context();

  // 先頭頂点を参照しない別のインデックスと属性順でも、パイプラインは再生成しない。
  Vec4 clips[] = {{-1, 1, 0, 1}, {2, 2, 0, 2}, {-4, -4, 0, 4}, {-1, 1, 0, 1}};
  const float Lights[] = {0.125f, 1, -0.25f, 0.75f};
  const unsigned Ids[] = {11, 22, 33, 44};
  const uint16_t First[] = {0, 1, 2}, Second[] = {3, 1, 2};
  const Stream StreamsA[] = {SoA("clipPosition", clips), SoA("light", Lights),
                             SoA("id", Ids)};
  const Stream StreamsB[] = {StreamsA[2], StreamsA[0], StreamsA[1]};
  const Mesh Meshes[] = {{StreamsA, First, std::size(clips)},
                         {StreamsB, Second, std::size(clips)}};
  std::array<MeshBinding, 2> bindings, references;
  for (size_t i = 0; i < bindings.size(); ++i)
  {
    Require(BindMesh(bindings[i], customPipeline, Meshes[i]) ==
            DrawResult::Success);
    Require(BindMesh(references[i], referencePipeline, Meshes[i]) ==
            DrawResult::Success);
  }

  for (int mode = 0; mode < 5; ++mode)
  {
    const size_t Which = mode % 2;
    const float Z = mode == 1 || mode == 3 ? -2.0f : 2.0f;
    for (auto& clip : clips)
    {
      clip.z = mode >= 3 ? Z * clip.w : 0;
    }
    if (mode == 1 || mode == 2)
    {
      clips[2].z = Z * clips[2].w;
    }
    callbacks = 0;
    uniform.writeDepth = mode != 2;
    std::array<Pixel, Height * ColorStride> actual{}, reference{};
    std::array<uint16_t, Height * DepthStride> depth;
    depth.fill(ClearDepth);
    const DepthBufferView Depth{depth, Width, Height, DepthStride};
    const DepthState State{DepthCompare::Always, uniform.writeDepth};
    const bool HasDepth = mode != 1;
    Require(Draw(renderer, customPipeline, bindings[Which], Vs, Custom,
                 BufferView{actual, Width, Height, ColorStride},
                 HasDepth ? &Depth : nullptr, View,
                 State) == DrawResult::Success);
    Require(Draw(renderer, referencePipeline, references[Which], Vs, Ps,
                 BufferView{reference, Width, Height, ColorStride}, nullptr,
                 View) == DrawResult::Success);
    Require(callbacks == (mode == 0 ? 1 : mode < 3 ? 2 : 0));
    size_t count = 0;
    for (int y = 0; y < Height; ++y)
    {
      for (size_t x = 0; x < DepthStride; ++x)
      {
        const bool Covered =
            x < Width && reference[y * ColorStride + x].id != 0;
        Require(depth[y * DepthStride + x] ==
                (Covered && HasDepth && uniform.writeDepth ? WrittenDepth
                                                           : ClearDepth));
        if (x < ColorStride)
        {
          const auto& actualPixel = actual[y * ColorStride + x];
          const auto& referencePixel = reference[y * ColorStride + x];
          Require(actualPixel.id == referencePixel.id &&
                  std::abs(actualPixel.value - referencePixel.value) < 2e-5f &&
                  std::abs(actualPixel.dx - referencePixel.dx) < 2e-5f &&
                  std::abs(actualPixel.dy - referencePixel.dy) < 2e-5f);
          if (Covered)
          {
            ++count;
            Require(actualPixel.id == Ids[Which == 0 ? 0 : 3]);
            if constexpr (std::same_as<In, Differential>)
            {
              Require(std::abs(actualPixel.dx) + std::abs(actualPixel.dy) > 0);
            }
          }
          else
          {
            Require(actualPixel.id == 0);
          }
        }
      }
    }
    Require((count != 0) == (mode < 3));
  }
}
/// @brief 補間・スパン生成を呼ばず、独自に重心の1画素のみを書き込む。
void Centroid(const ScreenTriangle<Plain>& tri,
              const RasterContext<unsigned, Uniform>& ctx)
{
  ++*ctx.uniform.callbacks;
  const auto Center = (tri.screen[0] + tri.screen[1] + tri.screen[2]) / 3.0f;
  const int X = static_cast<int>(Center.x), Y = static_cast<int>(Center.y);
  Require(ctx.depth == nullptr && ctx.bounds.x0 <= X && X < ctx.bounds.x1 &&
          ctx.bounds.y0 <= Y && Y < ctx.bounds.y1);
  Require(tri.values[1].light == 2 && tri.invW[1] == 0.5f &&
          tri.ndcZ[1] == 0.25f);
  ctx.target.pixels[Y * ctx.target.stride + X] = tri.values[0].id;
}

/// @brief 1三角形で1回のみ呼ぶこと、頂点入力を直接参照できることを確認する。
void CheckCentroid()
{
  const Vec4 Clips[] = {{-1, 1, 0, 1}, {2, 2, 0.5f, 2}, {-1, -1, 0, 1}};
  const float Lights[] = {1, 2, 3};
  const unsigned Ids[] = {41, 42, 43};
  const Stream Streams[] = {SoA("clipPosition", Clips), SoA("id", Ids),
                            SoA("light", Lights)};
  const uint16_t Indices[] = {0, 1, 2};
  int calls = 0;
  const Uniform U{&calls, false};
  const auto Vs = MakeVertexShader<Transform>()(U);
  const auto Custom = MakeTriangleRasterizer<Centroid>()(U);
  Pipeline pipeline;
  MeshBinding binding;
  Require(PreparePipeline(pipeline, Vs, Custom) == DrawResult::Success);
  Require(
      BindMesh(binding, pipeline, Mesh{Streams, Indices, std::size(Clips)}) ==
      DrawResult::Success);
  RenderStorage<4096, alignof(std::max_align_t)> storage;
  auto renderer = storage.Context();
  std::array<unsigned, Height * ColorStride> image{}, expected{};
  expected[(Height / 3) * ColorStride + Width / 3] = Ids[0];
  Require(Draw(renderer, pipeline, binding, Vs, Custom,
               BufferView{image, Width, Height, ColorStride}) ==
          DrawResult::Success);
  Require(calls == 1 && image == expected);
}

/// @brief
/// 固定小数点の範囲を超えても共有辺上の画素は隣接する片方のみが受け持つ。
void CheckWideSharedEdge()
{
  constexpr RasterBounds Bounds{1, 7, 1, 7};
  constexpr float Lo = -2048, Hi = 2056;
  constexpr Vec2 A{Lo, Lo}, B{Hi, Lo}, C{Lo, Hi}, D{Hi, Hi};
  const std::array<float, 3> Weights{1, 1, 1}, Z{};
  const std::array<Plain, 3> Values{};
  for (const bool Reverse : {false, true})
  {
    std::array<std::array<Vec2, 3>, 2> faces{{{A, B, C}, {B, D, C}}};
    std::array<unsigned, 64> visits{};
    for (auto& face : faces)
    {
      if (Reverse)
      {
        std::swap(face[0], face[1]);
      }
      const ScreenTriangle<Plain> Tri{face, Weights, Z, Values};
      Tri.ForEachSpan(Bounds,
                      [&](int y, int x0, int x1)
                      {
                        Require(y >= Bounds.y0 && y < Bounds.y1 &&
                                x0 >= Bounds.x0 && x0 < x1 && x1 <= Bounds.x1);
                        for (int x = x0; x < x1; ++x)
                        {
                          ++visits[y * 8 + x];
                        }
                      });
    }
    for (int y = 0; y < 8; ++y)
    {
      for (int x = 0; x < 8; ++x)
      {
        Require(visits[y * 8 + x] ==
                static_cast<unsigned>(x >= Bounds.x0 && x < Bounds.x1 &&
                                      y >= Bounds.y0 && y < Bounds.y1));
      }
    }
  }
}
}  // namespace

int main()
{
  CheckCentroid();
  CheckWideSharedEdge();
  Check<Plain>();
  Check<Differential>();
}
