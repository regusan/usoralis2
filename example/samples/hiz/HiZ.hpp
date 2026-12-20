#pragma once

#include <algorithm>
#include <cmath>
#include <samples/Rgb8.hpp>
#include <samples/SampleError.hpp>
#include <stdexcept>
#include <usoralis/Renderer.hpp>
#include <vector>

namespace samples::hiz
{
using namespace usoralis;
using usoralis::example::Rgb8;
/// @brief 半開の画素矩形。
struct Box
{
  int x0, y0, x1, y1;
};

/// @brief Hi-Zの各階層に格納する最大深度。
struct Level
{
  int width, height;
  std::vector<uint16_t> maxDepth;
};

/// @brief オクルーダーの深度から保守的な最大値ピラミッドを作る。
std::vector<Level> BuildHiZ(const DepthBufferView& z, int cell = 1);

/// @brief 矩形全域の深度を上から検査する。穴や同値はカリングしない。
inline bool Occluded(std::span<const Level> levels, Box box, uint16_t nearest,
                     int level, int x, int y)
{
  const int Side = 1 << level;
  if ((x + 1) * Side <= box.x0 || x * Side >= box.x1 ||
      (y + 1) * Side <= box.y0 || y * Side >= box.y1)
  {
    return true;
  }
  const auto& node = levels[level];
  if (x >= node.width || y >= node.height ||
      node.maxDepth[y * node.width + x] < nearest)
  {
    return true;
  }
  if (level == 0)
  {
    return false;
  }
  return Occluded(levels, box, nearest, level - 1, x * 2, y * 2) &&
         Occluded(levels, box, nearest, level - 1, x * 2 + 1, y * 2) &&
         Occluded(levels, box, nearest, level - 1, x * 2, y * 2 + 1) &&
         Occluded(levels, box, nearest, level - 1, x * 2 + 1, y * 2 + 1);
}

/// @brief VS/PSの共有設定。
struct Uniform
{
  Rgb8 color;
};
/// @brief 頂点位置。
struct Input
{
  Vec4 position;
};
/// @brief クリップ座標。
struct Output
{
  Vec4 clipPosition;
};
/// @brief 頂点属性を使わない画素入力。
struct Empty
{
};

/// @brief アプリ生成済みクリップ座標を渡す。
inline Output Vertex(const Input& in, const Uniform&)
{
  return {in.position};
}
/// @brief プリミティブごとの固定色。
inline Rgb8 Pixel(const Empty&, const Uniform& uniform)
{
  return uniform.color;
}

/// @brief 小さなローカル頂点表とインデックスを持つ手作りクラスタ。
struct Cluster
{
  Box box;
  float z;
  Rgb8 color;
  bool diamond;
};

/// @brief スクリーン座標からクリップ座標を生成する。
inline Vec4 ToClip(float x, float y, float z, int width, int height)
{
  return {2 * x / width - 1, 1 - 2 * y / height, z, 1};
}

/// @brief メッシュレット相当の独立した局所メッシュを一つ描画する。
template <auto Ps = Pixel, class Target>
inline void Submit(const Cluster& c, RenderContext& context,
                   const Pipeline& pipe, BufferView<Target> image,
                   const DepthBufferView& depth)
{
  const float X0 = static_cast<float>(c.box.x0);
  const float Y0 = static_cast<float>(c.box.y0);
  const float X1 = static_cast<float>(c.box.x1);
  const float Y1 = static_cast<float>(c.box.y1);
  const float Cx = 0.5f * (X0 + X1);
  const float Cy = 0.5f * (Y0 + Y1);
  const Vec4 Positions[]{
      ToClip(c.diamond ? Cx : X0, Y0, c.z, image.width, image.height),
      ToClip(X1, c.diamond ? Cy : Y0, c.z, image.width, image.height),
      ToClip(c.diamond ? Cx : X1, Y1, c.z, image.width, image.height),
      ToClip(X0, c.diamond ? Cy : Y1, c.z, image.width, image.height)};
  const uint16_t Indices[]{0, 2, 1, 0, 3, 2};
  const Stream Streams[]{SoA("position", Positions)};
  const Mesh Geometry{Streams, Indices, 4};
  const Uniform State{c.color};
  MeshBinding mesh;
  if (BindMesh(mesh, pipe, Geometry) != DrawResult::Success ||
      Draw(context, pipe, mesh, MakeVertexShader<Vertex>()(State),
           MakePixelShader<Ps>()(State), image, &depth) != DrawResult::Success)
  {
    Fail<std::runtime_error>("draw failed");
  }
}
/// @brief 比較参照とHi-Zで間引いた描画を同じ入力で行う。
inline bool DrawCluster(const Cluster& item, RenderContext& ctx,
                        const Pipeline& pipeline,
                        std::span<const Level> pyramid,
                        BufferView<Rgb8> reference,
                        const DepthBufferView& refDepth,
                        BufferView<Rgb8> culled,
                        const DepthBufferView& culledDepth)
{
  Submit(item, ctx, pipeline, reference, refDepth);
  const auto nearValue =
      static_cast<uint16_t>(std::floor((item.z + 1) * 32767.5f - 2));
  if (Occluded(pyramid, item.box, nearValue,
               static_cast<int>(pyramid.size()) - 1, 0, 0))
  {
    return false;
  }
  Submit(item, ctx, pipeline, culled, culledDepth);
  return true;
}
}  // namespace samples::hiz
