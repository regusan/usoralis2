#pragma once

#include <samples/Rgb8.hpp>
#include <samples/SampleError.hpp>
#include <usoralis/Renderer.hpp>

#include <algorithm>
#include <array>
#include <stdexcept>
#include <vector>

namespace samples::tile
{
using namespace usoralis;
using usoralis::example::Rgb8;
inline constexpr uint16_t Far = 0xffff;
inline constexpr Rgb8 Backdrop{14, 21, 43};

/// @brief 画面座標を持つ三角形とアプリのマテリアル。
struct Triangle
{
  std::array<int, 3> x, y;
  float z;
  Rgb8 color;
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

/// @brief 同じテストシーンを指定した画面サイズに合わせて作る。
std::vector<Triangle> MakeScene(int width, int height);

/// @brief 画面内に収まる保守的なタイル範囲へ三角形を登録する。
using BinList = std::vector<std::vector<std::size_t>>;
BinList BuildBins(std::span<const Triangle> scene, int width, int height,
                  int side);

/// @brief 指定ターゲットへ三角形を投入する。
template <auto Vs, auto Ps, class Target, class Material>
void Submit(const Triangle& t, RenderContext& context, const Pipeline& pipeline,
            BufferView<Target> color, const DepthBufferView& depth,
            const Viewport& viewport, const Material& material)
{
  Vec4 position[3];
  for (int i = 0; i < 3; ++i)
  {
    position[i] = {2.0f * static_cast<float>(t.x[i]) / viewport.width - 1,
                   1 - 2.0f * static_cast<float>(t.y[i]) / viewport.height, t.z,
                   1};
  }
  const uint16_t Indices[]{0, 1, 2};
  const Stream Streams[]{SoA("position", position)};
  const Mesh Geometry{Streams, Indices, 3};
  MeshBinding mesh;
  if (BindMesh(mesh, pipeline, Geometry) != DrawResult::Success ||
      Draw(context, pipeline, mesh, MakeVertexShader<Vs>()(material),
           MakePixelShader<Ps>()(material), color, &depth,
           viewport) != DrawResult::Success)
  {
    Fail<std::runtime_error>("draw failed");
  }
}

/// @brief 指定したタイルをカバーする三角形だけをサブミットする。
template <class DrawPrimitive>
void RenderTile(std::span<const Triangle> scene,
                std::span<const std::size_t> ids, int tx, int ty, int side,
                int width, int height, DrawPrimitive draw)
{
  const Viewport Target{-tx * side, -ty * side, width, height};
  for (auto id : ids)
  {
    draw(scene[id], id, Target);
  }
}
/// @brief 計算済みの座標を描画器へ渡す。
inline VertexOut Vertex(const VertexIn& in, const Rgb8&)
{
  return {in.position};
}
/// @brief 現在の三角形の色を返す。
inline Rgb8 Pixel(const Empty&, const Rgb8& color)
{
  return color;
}

/// @brief タイルの深度とカラーを直接書く。
inline void RenderForwardTile(std::span<const Triangle> scene,
                              std::span<const std::size_t> ids,
                              RenderContext& ctx, const Pipeline& pipeline,
                              BufferView<Rgb8> color,
                              const DepthBufferView& depth, int tx, int ty,
                              int side, int width, int height)
{
  RenderTile(scene, ids, tx, ty, side, width, height,
             [&](const Triangle& t, std::size_t, const Viewport& viewport)
             {
               Submit<Vertex, Pixel>(t, ctx, pipeline, color, depth, viewport,
                                     t.color);
             });
}
}  // namespace samples::tile
