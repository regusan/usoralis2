#pragma once

#include <array>
#include <cmath>
#include <glm/gtc/matrix_inverse.hpp>
#include <span>
#include "Courtyard.hpp"

namespace samples::courtyard
{
/// @brief 海面のレイが画面内の不透明物体から色を取れた回数。
struct ReflectionStats
{
  size_t hits = 0;
  size_t changed = 0;
};

/// @brief D16と画素中心からワールド座標を復元する。
inline Vec3 Reconstruct(const glm::mat4& inverse, float x, float y,
                        uint16_t depth, float width, float height)
{
  const Vec4 Clip{x * (2.0f / width) - 1.0f, 1.0f - y * (2.0f / height),
                  static_cast<float>(depth) * (2.0f / 65535.0f) - 1.0f, 1.0f};
  const Vec4 Point = inverse * Clip;
  return Vec3{Point} / Point.w;
}

/// @brief RGB565の元画像だけを読む、海面専用の画面空間反射。
inline ReflectionStats ReflectSea(const CameraState& camera,
                                  const BufferView<const Rgb565>& source,
                                  DepthBufferView depth,
                                  BufferView<Rgb565> output)
{
  const glm::mat4 Transform = camera.ViewProjection();
  const glm::mat4 Inverse = glm::inverse(Transform);
  const float Width = static_cast<float>(source.width);
  const float Height = static_cast<float>(source.height);
  const auto DistanceFromNdc = [&](float z)
  {
    return camera.projection[3][2] / (z + camera.projection[2][2]);
  };
  const auto DepthNdc = [](uint16_t z)
  {
    return static_cast<float>(z) * (2.0f / 65535.0f) - 1.0f;
  };
  ReflectionStats stats;
  for (int y = 0; y < source.height; ++y)
  {
    for (int x = 0; x < source.width; ++x)
    {
      const auto Z = depth.pixels[y * depth.stride + x];
      if (Z == 0xffffu)
      {
        continue;
      }
      const Vec3 World =
          Reconstruct(Inverse, x + .5f, y + .5f, Z, Width, Height);
      if (std::abs(World.y) > .022f)
      {
        continue;
      }
      const Vec3 View = glm::normalize(World - camera.eye);
      const Vec3 Normal = glm::normalize(
          Vec3{.017f * std::sin(World.x * 4.2f + World.z * 5.1f), 1,
               .021f * std::cos(World.x * 2.3f - World.z * 6.9f)});
      const Vec3 Ray = glm::reflect(View, Normal);
      float previousGap = -1.0f;
      // 始点を海面の上へずらし、海面自身が交差対象にならないようにする。
      constexpr int Steps = 34;
      constexpr float Step = .24f;
      for (int i = 1; i <= Steps; ++i)
      {
        const float Travel = i * Step;
        const Vec3 Probe = World + Vec3{0, .045f, 0} + Ray * Travel;
        const Vec4 Clip = Transform * Vec4{Probe, 1.0f};
        if (Clip.w <= 0)
        {
          break;
        }
        const Vec3 Ndc = Vec3{Clip} / Clip.w;
        const float U = (.5f + .5f * Ndc.x) * Width;
        const float V = (.5f - .5f * Ndc.y) * Height;
        if (U < 0 || U >= Width || V < 0 || V >= Height)
        {
          break;
        }
        const int X = static_cast<int>(U), Y = static_cast<int>(V);
        const auto OtherZ = depth.pixels[Y * depth.stride + X];
        if (OtherZ == 0xffffu)
        {
          previousGap = -1.0f;
          continue;
        }
        const float Gap =
            DistanceFromNdc(Ndc.z) - DistanceFromNdc(DepthNdc(OtherZ));
        const bool Crossed = Gap >= 0 && previousGap < 0;
        previousGap = Gap;
        if (!Crossed || Gap > .24f + .07f * Travel)
        {
          continue;
        }
        const Vec3 Hit =
            Reconstruct(Inverse, X + .5f, Y + .5f, OtherZ, Width, Height);
        if (Hit.y < .13f)
        {
          continue;
        }
        const float Edge = std::clamp(
            std::min({U, V, Width - U, Height - V}) / 18.0f, 0.0f, 1.0f);
        const float Grazing =
            std::clamp(1.0f + glm::dot(View, Normal), 0.0f, 1.0f);
        const float Mix =
            (.32f + .35f * Grazing) * Edge * (1.0f - Travel / 11.0f);
        const auto Expand565 = [](Rgb565 p)
        {
          return Vec3{
              static_cast<float>((p.value >> 11) & 31u) * (255.0f / 31.0f),
              static_cast<float>((p.value >> 5) & 63u) * (255.0f / 63.0f),
              static_cast<float>(p.value & 31u) * (255.0f / 31.0f)};
        };
        const Vec3 Reflection =
            Expand565(source.pixels[Y * source.stride + X]) *
            Vec3{.62f, .87f, .97f};
        const auto From = source.pixels[y * source.stride + x];
        const Vec3 Color = glm::mix(Expand565(From), Reflection, Mix);
        const Rgb565 Result{static_cast<uint8_t>(Color.r),
                            static_cast<uint8_t>(Color.g),
                            static_cast<uint8_t>(Color.b)};
        output.pixels[y * output.stride + x] = Result;
        ++stats.hits;
        stats.changed += From.value != Result.value;
        break;
      }
    }
  }
  return stats;
}
}  // namespace samples::courtyard
