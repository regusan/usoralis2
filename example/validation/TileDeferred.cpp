#include "BmpWriter.hpp"

#include <algorithm>
#include <array>
#include <iostream>
#include <stdexcept>
#include <usoralis/Renderer.hpp>
#include <vector>

namespace
{
using namespace usoralis;
using usoralis::example::Rgb8;
constexpr int Width = 256;
constexpr int Height = 192;
constexpr int Side = 32;
constexpr int Nx = Width / Side;
constexpr int Ny = Height / Side;
constexpr int Pixels = Width * Height;
constexpr int TilePixels = Side * Side;
constexpr uint16_t Far = 0xffff;
constexpr Rgb8 Backdrop{14, 21, 43};

/// @brief 画面座標を持つ三角形とアプリのマテリアル。
struct Triangle
{
  std::array<int, 3> x, y;
  float z;
  Rgb8 color;
};

/// @brief 可視性記録とシェーディング回数計測に使うUniform。
struct Material
{
  Rgb8 base;
  uint16_t id;
  std::size_t* shadeCalls;
};

/// @brief アプリが与える頂点クリップ座標。
struct VertexIn
{
  Vec4 position;
};
/// @brief VSのクリップ座標出力。
struct VertexOut
{
  Vec4 clipPosition;
};
/// @brief 固定色PSの空入力。
struct Empty
{
};

/// @brief 計算済みの座標を描画器へ渡す。
VertexOut Vertex(const VertexIn& in, const Material&)
{
  return {in.position};
}
/// @brief 現在の三角形の色を返す。
Rgb8 Shade(Rgb8 base)
{
  return {base.red, static_cast<uint8_t>((255 + 3 * base.green) / 4),
          static_cast<uint8_t>((255 + 3 * base.blue) / 4)};
}

/// @brief フォワード版では深度を通過するたびに着色する。
Rgb8 Pixel(const Empty&, const Material& material)
{
  ++*material.shadeCalls;
  return Shade(material.base);
}

/// @brief 可視性パスでは深度を通過した三角形のIDだけを記録する。
uint16_t Visibility(const Empty&, const Material& material)
{
  return material.id;
}

/// @brief 指定ターゲットへ三角形を投入する。
template <auto Main, class Target>
void Submit(const Triangle& t, RenderContext& context, const Pipeline& pipeline,
            BufferView<Target> color, const DepthBufferView& depth,
            const Viewport& viewport, const Material& material)
{
  Vec4 position[3];
  for (int i = 0; i < 3; ++i)
  {
    position[i] = {2.0f * static_cast<float>(t.x[i]) / Width - 1,
                   1 - 2.0f * static_cast<float>(t.y[i]) / Height, t.z, 1};
  }
  const uint16_t Indices[]{0, 1, 2};
  const Stream Streams[]{SoA("position", position)};
  const Mesh Geometry{Streams, Indices, 3};
  MeshBinding mesh;
  if (BindMesh(mesh, pipeline, Geometry) != DrawResult::Success ||
      Draw(context, pipeline, mesh, MakeVertexShader<Vertex>()(material),
           MakePixelShader<Main>()(material), color, &depth,
           viewport) != DrawResult::Success)
  {
    throw std::runtime_error("draw failed");
  }
}

/// @brief 背景の山とカラフルな小片を生成する。
std::vector<Triangle> Scene()
{
  std::vector<Triangle> scene{
      {{-15, 54, 120}, {170, 28, 170}, 0.51f, {57, 105, 155}},
      {{39, 145, 234}, {170, 12, 170}, 0.46f, {70, 147, 178}},
      {{133, 209, 270}, {170, 62, 170}, 0.25f, {42, 91, 144}},
      {{2, 137, 253}, {177, 127, 179}, -0.18f, {89, 69, 126}}};
  const Rgb8 Palette[]{
      {252, 174, 102}, {252, 213, 126}, {209, 100, 145}, {113, 211, 182}};
  for (int i = 0; i < 48; ++i)
  {
    const int X = (37 * i + 5) % Width;
    const int Y = (29 * i + 7) % Height;
    const int Size = 4 + i % 11;
    scene.push_back({{X - Size, X + Size / 2, X + Size},
                     {Y + Size, Y - Size, Y + Size / 2},
                     -0.79f + 0.026f * static_cast<float>(i),
                     Palette[i % 4]});
  }
  return scene;
}

/// @brief 画面内に収まる保守的なタイル範囲へ三角形を登録する。
auto BuildBins(const std::vector<Triangle>& scene)
{
  std::array<std::vector<std::size_t>, Nx * Ny> bins;
  for (std::size_t i = 0; i < scene.size(); ++i)
  {
    const auto& t = scene[i];
    const auto [Left, Right] = std::ranges::minmax(t.x);
    const auto [Top, Bottom] = std::ranges::minmax(t.y);
    if (Right < 0 || Left >= Width || Bottom < 0 || Top >= Height)
    {
      continue;
    }
    for (int y = std::max(Top, 0) / Side;
         y <= std::min(Bottom, Height - 1) / Side; ++y)
    {
      for (int x = std::max(Left, 0) / Side;
           x <= std::min(Right, Width - 1) / Side; ++x)
      {
        bins[y * Nx + x].push_back(i);
      }
    }
  }
  return bins;
}
}  // namespace

/// @brief タイル描画と全画面描画のRGB/D16を全画素で比較する。
int main()
try
{
  const auto Primitives = Scene();
  const auto Bins = BuildBins(Primitives);
  RenderStorage<8192, 16> storage;
  auto context = storage.Context();
  Pipeline pipeline;
  Pipeline visibilityPipeline;
  std::size_t forwardCalls = 0;
  std::size_t tileForwardCalls = 0;
  std::size_t deferredCalls = 0;
  const Material Setup{Backdrop, 0, &forwardCalls};
  if (PreparePipeline(pipeline, MakeVertexShader<Vertex>()(Setup),
                      MakePixelShader<Pixel>()(Setup)) != DrawResult::Success ||
      PreparePipeline(visibilityPipeline, MakeVertexShader<Vertex>()(Setup),
                      MakePixelShader<Visibility>()(Setup)) !=
          DrawResult::Success)
  {
    return 1;
  }
  std::array<Rgb8, Pixels> reference;
  std::array<uint16_t, Pixels> refZ;
  reference.fill(Backdrop);
  refZ.fill(Far);
  const DepthBufferView ReferenceDepth{refZ, Width, Height, Width};
  for (const auto& t : Primitives)
  {
    Submit<Pixel>(t, context, pipeline,
                  BufferView{reference, Width, Height, Width}, ReferenceDepth,
                  {0, 0, Width, Height}, {t.color, 0, &forwardCalls});
  }
  std::array<Rgb8, TilePixels> tileColor;
  std::array<uint16_t, TilePixels> tileZ;
  const DepthBufferView TileDepth{tileZ, Side, Side, Side};
  std::array<uint16_t, TilePixels> tileIds, deferredZ;
  const DepthBufferView DeferredDepth{deferredZ, Side, Side, Side};
  // 完成画像はファイル出力用。描画ターゲットとしては使わない。
  std::vector<Rgb8> composed(Pixels);
  std::size_t draws = 0;
  for (int ty = 0; ty < Ny; ++ty)
  {
    for (int tx = 0; tx < Nx; ++tx)
    {
      tileColor.fill(Backdrop);
      tileZ.fill(Far);
      tileIds.fill(0);
      deferredZ.fill(Far);
      const Viewport Current{-tx * Side, -ty * Side, Width, Height};
      for (auto id : Bins[ty * Nx + tx])
      {
        const auto& primitive = Primitives[id];
        const Material State{primitive.color, static_cast<uint16_t>(id + 1),
                             &tileForwardCalls};
        Submit<Pixel>(primitive, context, pipeline,
                      BufferView{tileColor, Side, Side, Side}, TileDepth,
                      Current, State);
        Submit<Visibility>(primitive, context, visibilityPipeline,
                           BufferView{tileIds, Side, Side, Side}, DeferredDepth,
                           Current, State);
        ++draws;
      }
      for (int y = 0; y < Side; ++y)
      {
        for (int x = 0; x < Side; ++x)
        {
          const int Src = y * Side + x;
          const int Dst = (ty * Side + y) * Width + tx * Side + x;
          const auto A = tileColor[Src];
          const auto B = reference[Dst];
          if (A.red != B.red || A.green != B.green || A.blue != B.blue ||
              tileZ[Src] != refZ[Dst])
          {
            std::cerr << "RGB/D16 mismatch at " << Dst << ": " << tileZ[Src]
                      << " vs " << refZ[Dst] << '\n';
            return 1;
          }
          Rgb8 resolved = Backdrop;
          if (tileIds[Src] != 0)
          {
            resolved = Shade(Primitives[tileIds[Src] - 1].color);
            ++deferredCalls;
          }
          if (resolved.red != B.red || resolved.green != B.green ||
              resolved.blue != B.blue || deferredZ[Src] != refZ[Dst])
          {
            std::cerr << "Deferred RGB/D16 mismatch at " << Dst << '\n';
            return 1;
          }
          composed[Dst] = resolved;
        }
      }
    }
  }
  std::cout << "Full/tile render targets (bytes): "
            << sizeof(reference) + sizeof(refZ) << '/'
            << sizeof(tileColor) + sizeof(tileZ)
            << ", full/binned/unbinned draws: " << Primitives.size() << '/'
            << draws << '/' << Primitives.size() * Bins.size()
            << ", RGB/D16 identical\n";
  std::cout << "Deferred target (ID+D16) bytes: "
            << sizeof(tileIds) + sizeof(deferredZ)
            << ", shading full/tile/deferred: " << forwardCalls << '/'
            << tileForwardCalls << '/' << deferredCalls << '\n';
  if (forwardCalls != tileForwardCalls || deferredCalls >= forwardCalls)
  {
    return 1;
  }
  return usoralis::example::WriteBmp24("tile-deferred.bmp", composed, Width,
                                       Height)
             ? 0
             : 1;
}
catch (const std::exception& error)
{
  std::cerr << error.what() << '\n';
  return 1;
}
