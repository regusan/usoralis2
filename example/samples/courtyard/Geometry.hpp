#pragma once

#include <array>
#include <limits>
#include <usoralis/Renderer.hpp>

namespace samples::courtyard
{
using namespace usoralis;
inline constexpr Vec3 RobotDeck{-6.65f, 1.21f, 4.15f};
inline constexpr Vec3 MainDeck{2.35f, 1.35f, .45f};
inline constexpr Vec3 SolarDeck{-6.60f, 1.23f, -5.10f};
inline constexpr Vec3 ControlDeck{5.65f, 1.43f, -5.65f};
inline constexpr uint32_t DeckSurface = 0x849398;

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

/// @brief 各設備を距離に応じた細かさで、1つの固定長ストリームに構築する。
struct CameraState;
enum class Detail;
[[nodiscard]] unsigned BuildCourt(Geometry& world, const CameraState& camera,
                                  float time, Detail mode);
}  // namespace samples::courtyard
