#pragma once

#include <cstdint>
#include <usoralis/Renderer.hpp>

namespace samples::courtyard
{
using namespace usoralis;

/// @brief 頂点の色とは独立した海上基地サンプル専用の材質ID。
enum class SurfaceMaterial : uint8_t
{
  Plain,
  Solar,
  Glazing,
  Wall,
  Freight,
  Sea,
  Deck,
  Coaming,
  Pile,
  Rim,
  Chord,
  Bracing,
};

/// @brief 既存の32ビット属性の上位1バイトに材質を格納する。
constexpr uint32_t WithMaterial(uint32_t rgb, SurfaceMaterial material)
{
  return (static_cast<uint32_t>(material) << 24u) | (rgb & 0xffffffu);
}

/// @brief 頂点属性から下位24ビットの色に依存せず材質を取り出す。
constexpr SurfaceMaterial MaterialOf(uint32_t packed)
{
  return static_cast<SurfaceMaterial>(packed >> 24u);
}

/// @brief 設備と貨物に使うテクスチャの材質を判別する。
constexpr bool IsOutpostMaterial(SurfaceMaterial material)
{
  switch (material)
  {
    case SurfaceMaterial::Solar:
    case SurfaceMaterial::Glazing:
    case SurfaceMaterial::Wall:
    case SurfaceMaterial::Freight:
      return true;
    default:
      return false;
  }
}

/// @brief RGB565の焼き込み素材を既存の0〜255色計算に戻す。
constexpr Vec3 DecodeMaterialRgb(uint16_t rgb)
{
  return {static_cast<float>(rgb >> 11u) * (255.0f / 31.0f),
          static_cast<float>((rgb >> 5u) & 63u) * (255.0f / 63.0f),
          static_cast<float>(rgb & 31u) * (255.0f / 31.0f)};
}

/// @brief ワールド座標に投影した床面、鉄骨、波打ち際の焼き込み材質。
Vec3 ShadeStructure(SurfaceMaterial material, Vec3 world, Vec3 normal,
                    Vec3 baseColor, bool rich);

/// @brief ワールド座標に投影した太陽電池、窓、外壁、コンテナの焼き込み材質。
Vec3 ShadeOutpost(SurfaceMaterial material, Vec3 world, Vec3 normal,
                  Vec3 baseColor, bool rich);

/// @brief 海面の同じ法線を空の反射・太陽ハイライト・SSRで使う。
struct WaterSample
{
  Vec3 normal;
  float variation, crest;
};

/// @brief 小さい周期テクスチャを世界座標で参照して波と色むらを得る。
WaterSample SampleWater(Vec3 world, bool rich);

/// @brief 空の反射と太陽のハイライト。SSRはメイン描画の後に別途行う。
Vec3 WaterLighting(const WaterSample& sample, Vec3 view, Vec3 light,
                   float visibility, bool rich);
}  // namespace samples::courtyard
