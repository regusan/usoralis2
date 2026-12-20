#include "OutpostMaterial.hpp"
#include "SurfaceMaterials.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace samples::courtyard
{
namespace
{
constexpr int TextureSize = 32;
constexpr unsigned LayerCount = 4;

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
      const int corner = (x / 8 + y / 16 * 2) & 3;
      const int glint = (x + y / 2) & 31;
      // 長手に走るバスバーと青い結晶むら。直射光や照明は焼かない。
      out[0][i] = static_cast<int8_t>((x % 8 == 0 || y % 16 == 0)
                                          ? 41
                                          : grain / 2 + streak / 3 +
                                                corner * 3 + (glint / 3) - 6);
      // 連続窓は下端に行くほど暗い。曇りと縦の窓桟を重ねる。
      const int tint = y - 13 + streak / 2 + grain / 5;
      out[1][i] = static_cast<int8_t>(x < 2 ? tint - 32 : tint);
      // 塗装した鋼板。水平の合わせ目や、締結部と雨だれを残す。
      const int seam = y == 0 ? -36 : (y == 1 ? 18 : 0);
      const int rivet = (x == 3 || x == 28) && y == 3 ? -36 : 0;
      out[2][i] = static_cast<int8_t>(grain / 3 + streak / 2 + seam + rivet);
      // 貨物コンテナの折板断面。溝の片側だけを明るくする。
      constexpr int Rib[]{-28, -24, -9, 11, 23, 23, 14, -2};
      out[3][i] = static_cast<int8_t>(Rib[x & 7] + grain / 2 + streak / 2 -
                                      (y < 3 ? 14 : 0));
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
static_assert(sizeof(Surface) == 4096 && sizeof(Minified) == 1024);

template <int Size>
int SampleSurface(const TextureSet<Size>& table, unsigned layer, float u,
                  float v)
{
  constexpr unsigned Mask = Size - 1u;
  const unsigned x =
      static_cast<unsigned>(static_cast<int>(std::floor(u * Size))) & Mask;
  const unsigned y =
      static_cast<unsigned>(static_cast<int>(std::floor(v * Size))) & Mask;
  return table[layer][y * Size + x];
}
}  // namespace

/// @brief 平面を向きに応じて投影し、焼き込み済みの材質を1回参照する。
Vec3 ShadeOutpost(uint32_t albedo, Vec3 world, Vec3 normal, Vec3 baseColor,
                  bool rich)
{
  const unsigned tag = albedo >> 24;
  if (tag < 1u || tag > LayerCount)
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
  }

  const unsigned layer = tag - 1u;
  const float sample =
      rich ? float(SampleSurface<TextureSize>(Surface, layer, u, v))
           : float(SampleSurface<TextureSize / 2>(Minified, layer, u, v));
  return baseColor +
         ((finish == OutpostFinish::Solar || finish == OutpostFinish::Glass)
              ? Vec3(.57f, .87f, 1.14f)
              : Vec3(.90f, .99f, .96f)) *
             sample;
}
}  // namespace samples::courtyard
