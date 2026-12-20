#include <numbers>
#include "Ibl.hpp"

namespace samples::ibl
{
namespace
{
/// @brief HDRのスタジオ環境。暖色窓、寒色パネル、床をアセットなしで作る。
Vec3 Studio(Vec3 d)
{
  const float Sky = std::clamp(d.y * 2 + .15f, 0.0f, 1.0f);
  const Vec3 WarmDirection = glm::normalize(Vec3{-.56f, .48f, -.68f});
  const Vec3 CoolDirection = glm::normalize(Vec3{.65f, .28f, -.68f});
  const float Warm = std::max(glm::dot(WarmDirection, d), 0.0f);
  const float Cool = std::max(glm::dot(CoolDirection, d), 0.0f);
  return glm::mix(Vec3{.025f, .036f, .057f}, Vec3{.21f, .34f, .56f}, Sky) +
         Vec3{7.0f, 4.2f, 1.55f} * std::pow(Warm, 100.0f) +
         Vec3{.6f, 2.0f, 4.6f} * std::pow(Cool, 45.0f);
}

}  // namespace

template <int FaceSize>
void EnvironmentMap<FaceSize>::Bake()
{
  constexpr int Samples = FaceSize == 16 ? 96 : 384;
  constexpr float GoldenAngle = 2.39996323f;
  for (int face = 0; face < 6; ++face)
  {
    for (int y = 0; y < FaceSize; ++y)
    {
      for (int x = 0; x < FaceSize; ++x)
      {
        const Vec2 Uv = 2.0f * (Vec2{x, y} + .5f) / float(FaceSize) - 1.0f;
        maps[0][face][y * FaceSize + x] = Studio(FaceDirection(face, Uv));
      }
    }
  }
  for (int face = 0; face < 6; ++face)
  {
    for (int y = 0; y < FaceSize; ++y)
    {
      for (int x = 0; x < FaceSize; ++x)
      {
        const Vec2 Uv = 2.0f * (Vec2{x, y} + .5f) / float(FaceSize) - 1.0f;
        const Vec3 N = FaceDirection(face, Uv);
        const Vec3 T = glm::normalize(glm::cross(
            std::abs(N.y) > .95f ? Vec3{1, 0, 0} : Vec3{0, 1, 0}, N));
        const Vec3 B = glm::cross(N, T);
        std::array<Vec3, Levels> sums{};
        sums.fill(Vec3{0});
        Vec3 diffuse{0};
        for (int i = 0; i < Samples; ++i)
        {
          const float U = (i + .5f) / Samples;
          const float Phi = i * GoldenAngle;
          const Vec3 Radial = std::cos(Phi) * T + std::sin(Phi) * B;
          // コサイン重み付き半球。平均入射光として扱い、簡易Lambertに使う。
          diffuse +=
              Sample(maps[0], std::sqrt(1 - U) * N + std::sqrt(U) * Radial);
          for (int level = 1; level < Levels; ++level)
          {
            const float R = float(level) / (Levels - 1);
            const float Z = 1 - U * R * R * .9f;
            sums[level] +=
                Sample(maps[0], Z * N + std::sqrt(1 - Z * Z) * Radial);
          }
        }
        irradiance[face][y * FaceSize + x] = diffuse / float(Samples);
        for (int level = 1; level < Levels; ++level)
        {
          maps[level][face][y * FaceSize + x] = sums[level] / float(Samples);
        }
      }
    }
  }
}

template void EnvironmentMap<32>::Bake();
template void EnvironmentMap<16>::Bake();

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
