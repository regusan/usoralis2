#include "SurfaceMaterials.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>

namespace samples::courtyard
{
namespace
{
constexpr int TileSide = 64;
constexpr unsigned Mask = TileSide - 1u;

/// @brief 周期ノイズを量子化し、XY傾斜と濃淡を16ビットに焼く。
consteval auto Bake()
{
  const auto Hash = [](unsigned x, unsigned y, unsigned seed)
  {
    unsigned n = x * 503u + y * 1987u + seed * 1423u;
    n = ((n >> 7u) ^ n) * 2246822519u;
    return static_cast<float>((n >> 19u) & 255u) * (1.0f / 255.0f);
  };
  const auto Noise = [&](float x, float y, unsigned scale, unsigned seed)
  {
    const float SX = x * scale / TileSide, SY = y * scale / TileSide;
    const auto IX = static_cast<int>(SX), IY = static_cast<int>(SY);
    const float U = SX - IX, V = SY - IY;
    const float A = U * U * (3.0f - 2.0f * U), B = V * V * (3.0f - 2.0f * V);
    const unsigned X = static_cast<unsigned>(IX) & (scale - 1u);
    const unsigned Y = static_cast<unsigned>(IY) & (scale - 1u);
    const unsigned NX = (X + 1u) & (scale - 1u), NY = (Y + 1u) & (scale - 1u);
    const float P = Hash(X, Y, seed) * (1 - A) + Hash(NX, Y, seed) * A;
    const float Q = Hash(X, NY, seed) * (1 - A) + Hash(NX, NY, seed) * A;
    return P * (1 - B) + Q * B;
  };
  const auto Height = [&](float x, float y)
  {
    return .39f * Noise(x, y, 4, 1) + .34f * Noise(x, y, 8, 2) +
           .21f * Noise(x, y, 16, 3) + .06f * Noise(x, y, 32, 4);
  };
  const auto Quantize = [](float x, unsigned limit)
  {
    return static_cast<uint16_t>(.5f + std::clamp(x, 0.0f, 1.0f) *
                                           static_cast<float>(limit));
  };
  std::array<uint16_t, TileSide * TileSide> texels{};
  for (int y = 0; y < TileSide; ++y)
  {
    for (int x = 0; x < TileSide; ++x)
    {
      const float X = static_cast<float>(x + TileSide);
      const float Y = static_cast<float>(y + TileSide);
      const auto U =
          Quantize(.5f + 2.45f * (Height(X + 1, Y) - Height(X - 1, Y)), 31);
      const auto V =
          Quantize(.5f + 2.45f * (Height(X, Y + 1) - Height(X, Y - 1)), 31);
      const auto Patch =
          Quantize(.62f * Noise(X, Y, 4, 15) + .38f * Noise(X, Y, 8, 17), 63);
      texels[y * TileSide + x] =
          static_cast<uint16_t>((U << 11u) | (V << 6u) | Patch);
    }
  }
  return texels;
}

constexpr auto Tile = Bake();
static_assert(sizeof(Tile) == 8192);

/// @brief 折り返す固定サイズの傾斜・濃淡マップ。
Vec3 Fetch(int x, int y)
{
  const auto Packed = Tile[(static_cast<unsigned>(y) & Mask) * TileSide +
                           (static_cast<unsigned>(x) & Mask)];
  return {static_cast<float>(Packed >> 11u) * (2.0f / 31.0f) - 1.0f,
          static_cast<float>((Packed >> 6u) & 31u) * (2.0f / 31.0f) - 1.0f,
          static_cast<float>(Packed & 63u) * (1.0f / 63.0f)};
}

Vec3 Read(float u, float v, bool rich)
{
  const float U = std::floor(u), V = std::floor(v);
  const int X = static_cast<int>(U), Y = static_cast<int>(V);
  const auto A = Fetch(X, Y);
  if (!rich)
  {
    return A;
  }
  const auto B = Fetch(X + 1, Y), C = Fetch(X, Y + 1), D = Fetch(X + 1, Y + 1);
  return glm::mix(glm::mix(A, B, u - U), glm::mix(C, D, u - U), v - V);
}
}  // namespace

WaterSample SampleWater(Vec3 world, bool rich)
{
  const auto Coarse = Read(world.x * 1.94f + world.z * 1.14f,
                           world.z * 3.65f - world.x * 1.08f, rich);
  Vec3 detail{};
  if (rich)
  {
    detail = Read(world.z * 8.04f - world.x * 5.08f + 21.0f,
                  world.x * 6.62f + world.z * 5.23f - 7.0f, true);
  }
  const float NX = Coarse.x * .111f + detail.y * .056f;
  const float NZ = Coarse.y * .159f - detail.x * .064f;
  // 折れた波頭が遠景で規則的な格子に見えないよう粗い波で位相をずらす。
  const float Drift =
      rich ? 5.5f * Coarse.z + 3.1f * detail.z : 2.6f * Coarse.z;
  const float Phase = .34f * world.x + (rich ? 2.31f : 1.24f) * world.z + Drift;
  const float High = 1.0f - std::abs(2.0f * (Phase - std::floor(Phase)) - 1.0f);
  const float Crest = std::max(0.0f, (High - .58f) * (1.0f / .42f));
  const float Breakup = rich ? .28f + .72f * detail.z : .27f + .73f * Coarse.z;
  return {glm::normalize(Vec3{NX, 1, NZ}),
          rich ? .70f * Coarse.z + .30f * detail.z : Coarse.z,
          Crest * Crest * Breakup * Breakup};
}

Vec3 WaterLighting(const WaterSample& sample, Vec3 view, Vec3 light,
                   float visibility, bool rich)
{
  const Vec3 N = sample.normal;
  const float Incident = std::clamp(glm::dot(view, N), 0.0f, 1.0f);
  const float Grazing = 1.0f - Incident;
  const float Grazing2 = Grazing * Grazing;
  const float Fresnel = .035f + .73f * Grazing2 * Grazing2 * Grazing;
  const Vec3 TowardSky = glm::reflect(-view, N);
  const Vec3 Sky = glm::mix(Vec3{144, 175, 196}, Vec3{50, 92, 131},
                            std::clamp(TowardSky.y, 0.0f, 1.0f));
  const float Drape = .9f + .21f * std::clamp(glm::dot(N, light), 0.0f, 1.0f);
  Vec3 color = glm::mix(Vec3{18, 40, 57}, Vec3{32, 69, 86}, sample.variation);
  color += Vec3{11, 19, 24} * sample.crest;
  color = glm::mix(color * Drape, Sky, .11f + Fresnel * .85f);
  color *= .70f + .30f * visibility;
  if (rich)
  {
    const float Ndh = std::max(glm::dot(N, glm::normalize(view + light)), 0.0f);
    const float H2 = Ndh * Ndh, H4 = H2 * H2, H8 = H4 * H4;
    color += (H8 * H8 * H8) * visibility * Vec3{81, 79, 66};
  }
  return color;
}
}  // namespace samples::courtyard
