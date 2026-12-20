#pragma once

#include <samples/tile/Tile.hpp>

namespace samples::tile_deferred
{
using namespace samples::tile;

/// @brief 可視性記録とシェーディング回数計測に使うUniform。
struct Material
{
  Rgb8 base;
  uint16_t id;
  std::size_t* shadeCalls;
};

/// @brief 計算済みの座標を描画器へ渡す。
inline VertexOut MaterialVertex(const VertexIn& in, const Material&)
{
  return {in.position};
}
/// @brief 現在の三角形の色を返す。
inline Rgb8 Shade(Rgb8 base)
{
  return {base.red, static_cast<uint8_t>((255 + 3 * base.green) / 4),
          static_cast<uint8_t>((255 + 3 * base.blue) / 4)};
}

/// @brief フォワード版では深度を通過するたびに着色する。
inline Rgb8 LitPixel(const Empty&, const Material& material)
{
  ++*material.shadeCalls;
  return Shade(material.base);
}

/// @brief 可視性パスでは深度を通過した三角形のIDだけを記録する。
inline uint16_t Visibility(const Empty&, const Material& material)
{
  return material.id;
}

/// @brief 可視三角形IDから色を一度だけ確定する。ゼロは未カバー画素。
inline Rgb8 Resolve(std::span<const Triangle> scene, uint16_t id,
                    std::size_t& shaded)
{
  if (id == 0)
  {
    return Backdrop;
  }
  ++shaded;
  return Shade(scene[id - 1].color);
}
/// @brief 比較用カラーと可視IDを、独立した深度を持つタイルに描く。
inline void RenderVisibilityTile(
    std::span<const Triangle> scene, std::span<const std::size_t> ids,
    RenderContext& ctx, const Pipeline& forward, const Pipeline& visibility,
    BufferView<Rgb8> color, const DepthBufferView& depth,
    BufferView<uint16_t> idsOut, const DepthBufferView& idDepth, int tx, int ty,
    int side, int width, int height, std::size_t& forwardCalls)
{
  RenderTile(scene, ids, tx, ty, side, width, height,
             [&](const Triangle& t, std::size_t index, const Viewport& viewport)
             {
               const Material material{
                   t.color, static_cast<uint16_t>(index + 1), &forwardCalls};
               Submit<MaterialVertex, LitPixel>(t, ctx, forward, color, depth,
                                                viewport, material);
               Submit<MaterialVertex, Visibility>(t, ctx, visibility, idsOut,
                                                  idDepth, viewport, material);
             });
}
}  // namespace samples::tile_deferred
