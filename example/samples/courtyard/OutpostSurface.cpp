#include "OutpostMaterial.hpp"
#include "SurfaceMaterials.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/common.hpp>

namespace samples::courtyard
{
namespace
{
constexpr int TextureSize = 32;
constexpr int SolarSize = 64;
constexpr unsigned LayerCount = 2;

#include "OutpostImages.inc"
static_assert(sizeof(SolarImage) == 8192 && sizeof(FreightImage) == 1024);

template <int Size>
using TextureSet = std::array<std::array<int8_t, Size * Size>, LayerCount>;

/// @brief すり傷や腐食のむらを焼くための固定シード。フレーム描画では呼ばない。
constexpr int Grain(unsigned x, unsigned y, unsigned seed)
{
  unsigned h = x * 0x1f123bb5u ^ y * 0x835749abU ^ seed;
  h ^= h >> 15;
  h *= 0x85ebca6bu;
  h ^= h >> 13;
  return static_cast<int>(h >> 27) - 16;
}

/// @brief ガラス・鋼板の模様を符号付き明度に焼き、1テクセル1バイトで格納する。
consteval TextureSet<TextureSize> BakeSurface()
{
  TextureSet<TextureSize> out{};
  for (int y = 0; y < TextureSize; ++y)
  {
    for (int x = 0; x < TextureSize; ++x)
    {
      const int i = y * TextureSize + x;
      const int grain = Grain(x, y, 0xc745fd56u);
      const int streak = Grain(x / 3, y / 9, 0xc6476145u);
      // 連続窓は下端に行くほど暗い。曇りと縦の窓桟を重ねる。
      const int tint = y - 13 + streak / 2 + grain / 5;
      out[0][i] = static_cast<int8_t>(x < 2 ? tint - 32 : tint);
      // 塗装した鋼板。水平の合わせ目や、締結部と雨だれを残す。
      const int seam = y == 0 ? -36 : (y == 1 ? 18 : 0);
      const int rivet = (x == 3 || x == 28) && y == 3 ? -36 : 0;
      out[1][i] = static_cast<int8_t>(grain / 3 + streak / 2 + seam + rivet);
    }
  }
  return out;
}

/// @brief 小さく写るLCD向けに、焼いた模様の2×2平均を持つ。
consteval TextureSet<TextureSize / 2> BakeMinified()
{
  const auto in = BakeSurface();
  TextureSet<TextureSize / 2> out{};
  for (unsigned layer = 0; layer < LayerCount; ++layer)
  {
    for (int y = 0; y < TextureSize / 2; ++y)
    {
      for (int x = 0; x < TextureSize / 2; ++x)
      {
        const int i = 2 * (y * TextureSize + x);
        out[layer][y * (TextureSize / 2) + x] = static_cast<int8_t>(
            (in[layer][i] + in[layer][i + 1] + in[layer][i + TextureSize] +
             in[layer][i + TextureSize + 1]) /
            4);
      }
    }
  }
  return out;
}

constexpr auto Surface = BakeSurface();
constexpr auto Minified = BakeMinified();
static_assert(sizeof(Surface) == 2048 && sizeof(Minified) == 512);

/// @brief 同じ生成素材を、LCD向けに2×2の面積平均で縮小する。
template <int Size, class T, class Average>
consteval auto HalfResolution(const std::array<T, Size * Size>& full,
                              Average average)
{
  std::array<T, (Size / 2) * (Size / 2)> small{};
  for (int y = 0; y < Size / 2; ++y)
  {
    for (int x = 0; x < Size / 2; ++x)
    {
      const int i = 2 * (y * Size + x);
      small[y * (Size / 2) + x] =
          average(full[i], full[i + 1], full[i + Size], full[i + Size + 1]);
    }
  }
  return small;
}

constexpr auto SolarSmall = HalfResolution<SolarSize>(
    SolarImage,
    [](uint16_t a, uint16_t b, uint16_t c, uint16_t d)
    {
      const auto channel = [&](unsigned bits, unsigned shift)
      {
        const unsigned mask = (1u << bits) - 1u;
        const unsigned sum = ((a >> shift) & mask) + ((b >> shift) & mask) +
                             ((c >> shift) & mask) + ((d >> shift) & mask);
        return ((sum + 2u) / 4u) << shift;
      };
      return static_cast<uint16_t>(channel(5u, 11u) | channel(6u, 5u) |
                                   channel(5u, 0u));
    });
constexpr auto FreightSmall = HalfResolution<TextureSize>(
    FreightImage,
    [](uint8_t a, uint8_t b, uint8_t c, uint8_t d)
    {
      return static_cast<uint8_t>((a + b + c + d + 2) / 4);
    });

/// @brief 傾いた太陽電池に、画像の青とセル間格子をそのまま貼る。
template <int Size>
Vec3 SampleSolar(const std::array<uint16_t, Size * Size>& tile, float u,
                 float v, bool filter)
{
  const float px = std::clamp(u, 0.0f, 1.0f) * (Size - 1);
  const float py = std::clamp(v, 0.0f, 1.0f) * (Size - 1);
  const auto texel = [&](int x, int y)
  {
    return DecodeMaterialRgb(tile[y * Size + x]);
  };
  if (!filter)
  {
    return texel(static_cast<int>(px + .5f), static_cast<int>(py + .5f));
  }
  const int x = static_cast<int>(px), y = static_cast<int>(py);
  const int nextX = std::min(x + 1, Size - 1),
            nextY = std::min(y + 1, Size - 1);
  return glm::mix(glm::mix(texel(x, y), texel(nextX, y), px - x),
                  glm::mix(texel(x, nextY), texel(nextX, nextY), px - x),
                  py - y);
}

/// @brief 世界座標で繰り返す材質の参照先。
template <int Size>
unsigned SampleIndex(float u, float v)
{
  constexpr unsigned Mask = Size - 1u;
  const unsigned x =
      static_cast<unsigned>(static_cast<int>(std::floor(u * Size))) & Mask;
  const unsigned y =
      static_cast<unsigned>(static_cast<int>(std::floor(v * Size))) & Mask;
  return y * Size + x;
}

}  // namespace

/// @brief 平面を向きに応じて投影し、焼き込み済みの材質を1回参照する。
Vec3 ShadeOutpost(uint32_t albedo, Vec3 world, Vec3 normal, Vec3 baseColor,
                  bool rich)
{
  const unsigned tag = albedo >> 24;
  if (tag < 1u || tag > static_cast<unsigned>(OutpostFinish::Freight))
  {
    return baseColor;
  }

  const auto finish = static_cast<OutpostFinish>(tag);
  const bool roof = std::abs(normal.y) > .72f;
  const float axis =
      std::abs(normal.x) > std::abs(normal.z) ? world.z : world.x;
  float u = (roof ? world.x : axis) * .84f;
  float v = (roof ? world.z : world.y) * 1.20f;
  if (finish == OutpostFinish::Solar)
  {
    const float center = world.x < SolarDeck.x ? -1.04f : 1.04f;
    u = ((world.x - SolarDeck.x) - center) / 1.90f + .5f;
    v = ((world.z - SolarDeck.z) - .38f) / 1.50f + .5f;
    const Vec3 image =
        rich ? SampleSolar<SolarSize>(SolarImage, u, v, true)
             : SampleSolar<SolarSize / 2>(SolarSmall, u, v, false);
    return image * 1.13f + baseColor * .11f;
  }
  else if (finish == OutpostFinish::Glass)
  {
    const bool control = world.x > 0.0f;
    const float low = control ? ControlDeck.y + .62f : SolarDeck.y + 1.26f;
    const float height = control ? .29f : .31f;
    const float t = (world.y - low) / height;
    u = axis * 1.44f;
    v = std::clamp(t, 0.0f, .98f);
  }
  else if (finish == OutpostFinish::Freight)
  {
    u *= 1.62f;
    v *= .95f;
    const float grain = rich ? FreightImage[SampleIndex<TextureSize>(u, v)]
                             : FreightSmall[SampleIndex<TextureSize / 2>(u, v)];
    const float delta = grain - 128.0f;
    return baseColor * (1.0f + delta * .0081f) + Vec3{.12f, .10f, .09f} * delta;
  }

  const unsigned layer = tag - static_cast<unsigned>(OutpostFinish::Glass);
  const float sample =
      rich ? Surface[layer][SampleIndex<TextureSize>(u, v)]
           : Minified[layer][SampleIndex<TextureSize / 2>(u, v)];
  return baseColor + (finish == OutpostFinish::Glass ? Vec3(.57f, .87f, 1.14f)
                                                     : Vec3(.90f, .99f, .96f)) *
                         sample;
}
}  // namespace samples::courtyard
