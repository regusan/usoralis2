#include "SurfaceMaterials.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <glm/common.hpp>

namespace samples::courtyard
{
namespace
{
constexpr int Extent = 64;
constexpr int WrapMask = Extent - 1;
#include "StructureImages.inc"
static_assert(sizeof(DeckImage) == 4096 && sizeof(SteelImage) == 8192);

/// @brief ワールド座標を周期化する。高品質版のみ4点補間する。
template <class Table, class Decode>
auto Read(const Table& tile, float u, float v, bool rich, Decode decode)
{
  // タイル周期の整数倍を足す。シーン範囲で座標を正にし、floorを避ける。
  u += 1024.0f;
  v += 1024.0f;
  const int x = static_cast<int>(u), y = static_cast<int>(v);
  const auto texel = [&](int tx, int ty)
  {
    return decode(tile[(ty & WrapMask) * Extent + (tx & WrapMask)]);
  };
  const auto first = texel(x, y);
  if (!rich)
  {
    return first;
  }
  const float fu = u - static_cast<float>(x), fv = v - static_cast<float>(y);
  return glm::mix(glm::mix(first, texel(x + 1, y), fu),
                  glm::mix(texel(x, y + 1), texel(x + 1, y + 1), fu), fv);
}
}  // namespace

/// @brief 甲板の骨材、鋼板の雨筋、支柱の浅い潮位染みを塗装に重ねる。
Vec3 ShadeStructure(SurfaceMaterial material, Vec3 world, Vec3 normal,
                    Vec3 baseColor, bool rich)
{
  if (material == SurfaceMaterial::Deck)
  {
    const float u = world.x * 14.1f + world.z * 2.06f;
    const float v = world.z * 15.4f - world.x * 1.27f;
    constexpr auto Decode = [](uint8_t texel)
    {
      return static_cast<float>(texel);
    };
    const float grain = Read(DeckImage, u, v, rich, Decode) - 128.0f;
    const float field =
        rich
            ? Read(DeckImage, u * .61f + 20.0f, v * .45f, true, Decode) - 128.0f
            : 0.0f;
    return baseColor * (1.0f + grain * .0042f + field * .0018f) +
           Vec3{.10f, .04f, -.05f} * grain;
  }

  switch (material)
  {
    case SurfaceMaterial::Coaming:
    case SurfaceMaterial::Pile:
    case SurfaceMaterial::Rim:
    case SurfaceMaterial::Chord:
    case SurfaceMaterial::Bracing:
      break;
    default:
      return baseColor;
  }
  const bool isPile = material == SurfaceMaterial::Pile;
  const bool horizontal = std::abs(normal.y) > .79f;
  const float u = std::abs(normal.x) > std::abs(normal.z) ? world.z : world.x;
  const float v = horizontal ? world.z * 19.0f : world.y * 30.0f;
  const Vec3 finish =
      Read(SteelImage, u * 24.0f + world.z * .31f, v, rich, DecodeMaterialRgb);
  const float delta = finish.y - 121.0f;
  Vec3 paint =
      baseColor *
      (Vec3{.20f} + finish * Vec3{.80f / 112.0f, .80f / 121.0f, .80f / 127.0f});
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
