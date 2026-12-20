#pragma once

#include <array>
#include <limits>
#include <usoralis/Renderer.hpp>

namespace samples::courtyard
{
using namespace usoralis;
/// @brief 生成した面を固定長のSoAへまとめる。
struct Geometry
{
  static constexpr size_t MaxVertices = 4096;
  static constexpr size_t MaxIndices = 6144;
  static_assert(MaxVertices - 1 <= std::numeric_limits<uint16_t>::max());
  static_assert(MaxIndices / 6 * 4 <= MaxVertices);
  Vec3 positions[MaxVertices];
  Vec3 normals[MaxVertices];
  uint32_t albedos[MaxVertices];
  uint16_t indices[MaxIndices];
  size_t vertexCount = 0, indexCount = 0;

  bool full = false;

  void Reset();
  void Quad(Vec3 a, Vec3 b, Vec3 c, Vec3 d, uint32_t color);
  void Box(Vec3 lo, Vec3 hi, uint32_t color);
  std::array<Stream, 3> Streams() const;
  Mesh View(std::span<const Stream> streams) const;
};

/// @brief 中庭の資材を、呼び出し側が所有する配列へ構築する。
void BuildCourt(Geometry& world, Vec3 cart, float time);
/// @brief 平面図の資材を、呼び出し側が所有する配列へ構築する。
void BuildMap(Geometry& map, Vec3 cart);
}  // namespace samples::courtyard
