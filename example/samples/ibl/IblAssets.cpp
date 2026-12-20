#include <numbers>
#include "Ibl.hpp"

namespace samples::ibl
{
namespace
{
#include "StudioProbe.inc"

constexpr std::array<int, Levels> Sizes{32, 16, 8, 4, 2};
constexpr std::array<int, Levels> Offsets = []
{
  std::array<int, Levels> offsets{};
  for (int i = 1; i < Levels; ++i)
  {
    offsets[i] = offsets[i - 1] + 6 * (Sizes[i - 1] + 2) * (Sizes[i - 1] + 2);
  }
  return offsets;
}();
static_assert(sizeof(Specular) ==
              3 * (Offsets.back() +
                   6 * (Sizes.back() + 2) * (Sizes.back() + 2)));

/// @brief 0〜6の線形HDR値を格納した8ビットRGBを復号する。
Vec3 ReadRadiance(int index)
{
  const auto* s = Specular + 3 * index;
  return Vec3{s[0], s[1], s[2]} * (6.0f / 255.0f);
}
}  // namespace

const std::array<Vec3, 6> AmbientCube{Ambient[0], Ambient[1], Ambient[2],
                                      Ambient[3], Ambient[4], Ambient[5]};

Vec3 Reflection(Vec3 direction, int level)
{
  level = std::clamp(level, 0, Levels - 1);
  const int size = Sizes[level];
  const auto [face, uv] = FaceAddress(direction);
  // 外周1 texelも隣接面方向からベイク済み。粗い段でもエッジで値を固定しない。
  const int stride = size + 2;
  const int offset = Offsets[level] + face * stride * stride;
  const Vec2 texel =
      (glm::clamp(uv, Vec2{-1}, Vec2{1}) * .5f + .5f) * float(size) + .5f;
  const int x = static_cast<int>(texel.x), y = static_cast<int>(texel.y);
  const Vec2 t = texel - Vec2{x, y};
  const int p = offset + y * stride + x;
  const auto top = glm::mix(ReadRadiance(p), ReadRadiance(p + 1), t.x);
  const auto bottom =
      glm::mix(ReadRadiance(p + stride), ReadRadiance(p + stride + 1), t.x);
  return glm::mix(top, bottom, t.y);
}

void SphereGeometry::Build()
{
  constexpr float Pi = std::numbers::pi_v<float>;
  for (int ring = 0; ring <= Rings; ++ring)
  {
    const float Theta = Pi * ring / Rings;
    for (int segment = 0; segment < Segments; ++segment)
    {
      const float Phi = 2 * Pi * segment / Segments;
      positions[ring * Segments + segment] = {std::sin(Theta) * std::cos(Phi),
                                              std::cos(Theta),
                                              std::sin(Theta) * std::sin(Phi)};
    }
  }
  int count = 0;
  for (uint16_t r = 0; r < Rings; ++r)
  {
    for (uint16_t s = 0; s < Segments; ++s)
    {
      const uint16_t A = r * Segments + s;
      const uint16_t B = r * Segments + ((s + 1) % Segments);
      for (const uint16_t Id : {A, B, static_cast<uint16_t>(A + Segments), B,
                                static_cast<uint16_t>(B + Segments),
                                static_cast<uint16_t>(A + Segments)})
      {
        indices[count++] = Id;
      }
    }
  }
}
}  // namespace samples::ibl
