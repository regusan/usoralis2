#include "Geometry.hpp"
#include "SurfaceMaterials.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace samples::courtyard
{
namespace
{
constexpr int Extent = 64;
constexpr int WrapMask = Extent - 1;
using Texture = std::array<uint8_t, Extent * Extent>;

/// @brief 焼き込み専用の決定的な粒。描画ループでは呼び出さない。
constexpr float Noise(int x, int y, uint32_t seed)
{
  uint32_t i = static_cast<uint32_t>(x) * 0x9e3779b1u +
               static_cast<uint32_t>(y) * 0x85ebca77u + seed;
  i ^= i >> 16u;
  i *= 0x7feb352du;
  i ^= i >> 15u;
  i *= 0x846ca68bu;
  i ^= i >> 16u;
  return static_cast<float>(i & 255u) * (1.0f / 255.0f);
}

constexpr float Mix(float a, float b, float t)
{
  return a + (b - a) * t;
}

/// @brief 縦横で異なる繰り返し周期を持つ、継ぎ目のない焼き込みノイズ。
constexpr float Cloud(int x, int y, int sizeX, int sizeY, uint32_t seed)
{
  const int x0 = x / sizeX, y0 = y / sizeY;
  const int x1 = (x0 + 1) % (Extent / sizeX);
  const int y1 = (y0 + 1) % (Extent / sizeY);
  float fx = static_cast<float>(x % sizeX) / static_cast<float>(sizeX);
  float fy = static_cast<float>(y % sizeY) / static_cast<float>(sizeY);
  fx *= fx * (3.0f - 2.0f * fx);
  fy *= fy * (3.0f - 2.0f * fy);
  return Mix(Mix(Noise(x0, y0, seed), Noise(x1, y0, seed), fx),
             Mix(Noise(x0, y1, seed), Noise(x1, y1, seed), fx), fy);
}

consteval Texture BakeDeck()
{
  Texture tile{};
  for (int y = 0; y < Extent; ++y)
  {
    for (int x = 0; x < Extent; ++x)
    {
      const float field = Cloud(x, y, 16, 16, 139);
      const float scatter = Cloud(x, y, 4, 4, 741);
      const float wear = Cloud(x, y, 8, 16, 877);
      const float grain = Noise(x, y, 1250);
      const float grit = std::max(0.0f, grain - .92f) * 170.0f;
      const float spot = std::max(0.0f, .38f - wear) * 42.0f;
      tile[y * Extent + x] = static_cast<uint8_t>(
          128.0f + (field - .5f) * 43.0f + (scatter - .5f) * 16.0f +
          (grain - .5f) * 7.0f - grit - spot);
    }
  }
  return tile;
}

consteval Texture BakeSteel()
{
  Texture tile{};
  for (int y = 0; y < Extent; ++y)
  {
    for (int x = 0; x < Extent; ++x)
    {
      const float runs = Cloud(x, y, 4, 32, 151);
      const float patch = Cloud(x, y, 16, 8, 1386);
      const float rust = Cloud(x, y, 4, 16, 828);
      const float grain = Noise(x, y, 277);
      tile[y * Extent + x] = static_cast<uint8_t>(
          128.0f + (runs - .5f) * 57.0f + (patch - .5f) * 27.0f +
          (grain - .5f) * 6.0f + std::max(0.0f, rust - .65f) * 65.0f);
    }
  }
  return tile;
}

alignas(8) constexpr Texture DeckGrain = BakeDeck();
alignas(8) constexpr Texture SteelGrain = BakeSteel();

/// @brief ワールド座標を周期化する。高品質版のみ4点補間する。
float Read(const Texture& tile, float u, float v, bool rich)
{
  // タイル周期の整数倍を足す。シーン範囲で座標を正にし、floorを避ける。
  u += 1024.0f;
  v += 1024.0f;
  const int x = static_cast<int>(u), y = static_cast<int>(v);
  const auto texel = [&](int tx, int ty)
  {
    return static_cast<float>(tile[(ty & WrapMask) * Extent + (tx & WrapMask)]);
  };
  const float first = texel(x, y);
  if (!rich)
  {
    return first;
  }
  const float fu = u - static_cast<float>(x), fv = v - static_cast<float>(y);
  return Mix(Mix(first, texel(x + 1, y), fu),
             Mix(texel(x, y + 1), texel(x + 1, y + 1), fu), fv);
}
}  // namespace

/// @brief 甲板の骨材、鋼板の雨筋、支柱の浅い潮位染みを塗装に重ねる。
Vec3 ShadeStructure(uint32_t albedo, Vec3 world, Vec3 normal, Vec3 baseColor,
                    bool rich)
{
  if (albedo == DeckSurface)
  {
    const float u = world.x * 14.1f + world.z * 2.06f;
    const float v = world.z * 15.4f - world.x * 1.27f;
    const float grain = Read(DeckGrain, u, v, rich) - 128.0f;
    const float field =
        rich ? Read(DeckGrain, u * .61f + 20.0f, v * .45f, true) - 128.0f
             : 0.0f;
    return baseColor * (1.0f + grain * .0064f + field * .0027f) +
           Vec3{.15f, .04f, -.08f} * grain;
  }

  switch (albedo)
  {
    case 0x51636c:  // 甲板側面
    case 0x48575a:  // 支柱
    case 0xa4afb0:  // 縁材
    case 0x526875:  // トラスの弦
    case 0x80949a:  // トラスの斜材
      break;
    default:
      return baseColor;
  }
  const bool isPile = albedo == 0x48575a;
  const bool horizontal = std::abs(normal.y) > .79f;
  const float u = std::abs(normal.x) > std::abs(normal.z) ? world.z : world.x;
  const float v = horizontal ? world.z * 19.0f : world.y * 30.0f;
  const float grain = Read(SteelGrain, u * 24.0f + world.z * .31f, v, rich);
  const float delta = grain - 128.0f;
  const float oxide = std::clamp((grain - 139.0f) * .031f, 0.0f, .31f);
  Vec3 paint = baseColor * (1.0f + delta * .007f);
  paint = paint * (1.0f - oxide) + Vec3{106, 77, 57} * oxide;
  if (isPile)
  {
    const float tide =
        std::clamp((.38f + delta * .0035f - world.y) * 3.9f, 0.0f, .66f);
    // 生物汚れだけでは暗くなりすぎるので、満潮付近に細い塩の帯を残す。
    const float salt =
        std::max(0.0f, .08f - std::abs(world.y - (.39f + delta * .0017f))) *
        110.0f;
    paint = paint * (1.0f - tide) + Vec3{47, 57, 48} * tide +
            Vec3{1.0f, .97f, .87f} * salt;
  }
  return paint;
}
}  // namespace samples::courtyard
