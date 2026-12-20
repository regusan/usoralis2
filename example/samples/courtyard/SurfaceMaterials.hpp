#pragma once

#include <cstdint>
#include <usoralis/Renderer.hpp>

namespace samples::courtyard
{
using namespace usoralis;

/// @brief ワールド座標に投影した床面、鉄骨、波打ち際の焼き込み材質。
Vec3 ShadeStructure(uint32_t albedo, Vec3 world, Vec3 normal, Vec3 baseColor,
                    bool rich);

/// @brief ワールド座標に投影した太陽電池、窓、外壁、コンテナの焼き込み材質。
Vec3 ShadeOutpost(uint32_t albedo, Vec3 world, Vec3 normal, Vec3 baseColor,
                  bool rich);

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
