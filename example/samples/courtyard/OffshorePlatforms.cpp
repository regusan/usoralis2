#include "Geometry.hpp"
#include "SurfaceMaterials.hpp"

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>

namespace samples::courtyard
{
namespace
{
constexpr uint32_t Deck = WithMaterial(0x849398, SurfaceMaterial::Deck);
constexpr uint32_t Coaming = WithMaterial(0x51636c, SurfaceMaterial::Coaming);
constexpr uint32_t Pillar = WithMaterial(0x48575a, SurfaceMaterial::Pile);
constexpr uint32_t Rim = WithMaterial(0xa4afb0, SurfaceMaterial::Rim);
constexpr uint32_t Chord = WithMaterial(0x526875, SurfaceMaterial::Chord);
constexpr uint32_t Bracing = WithMaterial(0x80949a, SurfaceMaterial::Bracing);
constexpr uint32_t Stripe = 0xe2ae55;

using Ring = std::array<Vec3, 8>;

/// @brief 水平な八角甲板を、上向きの巻き順で作る。
Ring Outline(Vec3 c, float x, float z, float cut)
{
  return {c + Vec3{-x + cut, 0, -z}, c + Vec3{-x, 0, -z + cut},
          c + Vec3{-x, 0, z - cut},  c + Vec3{-x + cut, 0, z},
          c + Vec3{x - cut, 0, z},   c + Vec3{x, 0, z - cut},
          c + Vec3{x, 0, -z + cut},  c + Vec3{x - cut, 0, -z}};
}

/// @brief 見えない底・上面は生成せず、海面を貫くテーパー付きの杭を作る。
void AddPile(Geometry& world, Vec3 top, float radius)
{
  constexpr std::array<Vec3, 4> Corners{Vec3{-1, 0, -1}, Vec3{-1, 0, 1},
                                        Vec3{1, 0, 1}, Vec3{1, 0, -1}};
  for (std::size_t i = 0; i < Corners.size(); ++i)
  {
    const Vec3 a = Corners[i], b = Corners[(i + 1) % Corners.size()];
    const Vec3 foot{top.x, -0.10f, top.z};
    world.Quad(top + b * radius, top + a * radius, foot + a * (radius * 0.82f),
               foot + b * (radius * 0.82f), Pillar);
  }
}

/// @brief 切り欠き甲板と離れた支持脚は両LODで輪郭を保つ。
void AddDeck(Geometry& world, Vec3 center, float x, float z, bool detailed)
{
  const float cut = std::min(x, z) * 0.27f;
  const Ring top = Outline(center, x, z, cut);
  for (int i = 1; i <= 5; i += 2)
  {
    world.Quad(top[0], top[i], top[i + 1], top[i + 2], Deck);
  }
  const Ring bottom =
      Outline(center - Vec3{0, 0.39f, 0}, x - 0.10f, z - 0.10f, cut * 0.88f);
  const Ring stripe =
      Outline(center + Vec3{0, 0.012f, 0}, x - 0.10f, z - 0.10f, cut * 0.92f);
  const Ring inside =
      Outline(center + Vec3{0, 0.012f, 0}, x - 0.16f, z - 0.16f, cut * 0.88f);
  for (std::size_t i = 0; i < top.size(); ++i)
  {
    const auto j = (i + 1) % top.size();
    world.Quad(top[j], top[i], bottom[i], bottom[j], Coaming);
    if (detailed)
    {
      // 破線は角と角の間だけに入れ、桁をつなぐブリッジの下へ巻き込まない。
      if ((i & 1u) != 0u)
      {
        const Vec3 s0 = glm::mix(stripe[i], stripe[j], 0.08f);
        const Vec3 s1 = glm::mix(stripe[i], stripe[j], 0.33f);
        const Vec3 t0 = glm::mix(inside[i], inside[j], 0.08f);
        const Vec3 t1 = glm::mix(inside[i], inside[j], 0.33f);
        world.Quad(s0, s1, t1, t0, Stripe);
      }
      // 下段のコンクリートより明るい鋼製縁材。面は重ねない。
      const Vec3 lip{0, 0.09f, 0};
      world.Quad(bottom[j], bottom[i], bottom[i] - lip, bottom[j] - lip, Rim);
    }
  }
  for (const float dx : {-1.0f, 1.0f})
  {
    for (const float dz : {-1.0f, 1.0f})
    {
      AddPile(world, center + Vec3{dx * x * .61f, -.38f, dz * z * .56f},
              std::min(x, z) * .23f);
    }
  }
}

/// @brief 側面の帯を外向きに張る。上下の弦と斜材を板ポリゴンにする。
void AddRibbon(Geometry& world, Vec3 a, Vec3 b, float height, bool reverse,
               uint32_t color)
{
  const Vec3 half{0, height * .5f, 0};
  if (reverse)
  {
    world.Quad(b - half, a - half, a + half, b + half, color);
  }
  else
  {
    world.Quad(a - half, b - half, b + half, a + half, color);
  }
}

/// @brief 床下のウォーレントラスは、遠景で弦のみへ落とす。
void AddBridge(Geometry& world, Vec3 a, Vec3 b, float width, bool detailed)
{
  const Vec3 forward = glm::normalize(Vec3{b.x - a.x, 0, b.z - a.z});
  const Vec3 side{-forward.z, 0, forward.x};
  const Vec3 edge = side * (width * .5f);
  // 斜めに接する端の三角隙間を塞ぐ。甲板より少し低くして同一平面を避ける。
  a -= forward * (width * .70f) + Vec3{0, .035f, 0};
  b += forward * (width * .70f) - Vec3{0, .035f, 0};
  world.Quad(a - edge, a + edge, b + edge, b - edge, Deck);
  for (const float sign : {-1.0f, 1.0f})
  {
    const Vec3 offset = edge * sign;
    const Vec3 aTop = a + offset - Vec3{0, .055f, 0};
    const Vec3 bTop = b + offset - Vec3{0, .055f, 0};
    const Vec3 drop{0, .34f, 0};
    AddRibbon(world, aTop, bTop, .12f, sign < 0, Chord);
    AddRibbon(world, aTop - drop, bTop - drop, .075f, sign < 0, Chord);
    if (detailed)
    {
      // 上の細い手すりは高いカメラからも連絡橋の輪郭を残す。
      const Vec3 lift{0, .39f, 0};
      AddRibbon(world, aTop + lift, bTop + lift, .045f, sign < 0, Rim);
      for (int k = 0; k < 5; ++k)
      {
        const float t = .12f + .19f * static_cast<float>(k);
        const Vec3 post = glm::mix(aTop, bTop, t);
        const Vec3 narrow = forward * .024f;
        if (sign < 0)
        {
          world.Quad(post + narrow, post - narrow, post + lift - narrow,
                     post + lift + narrow, Coaming);
        }
        else
        {
          world.Quad(post - narrow, post + narrow, post + lift + narrow,
                     post + lift - narrow, Coaming);
        }
      }
      for (int k = 0; k < 6; ++k)
      {
        const Vec3 start = glm::mix(aTop, bTop, static_cast<float>(k) / 6);
        const Vec3 end = glm::mix(aTop, bTop, static_cast<float>(k + 1) / 6);
        AddRibbon(world, start - ((k & 1) ? drop : Vec3{0}),
                  end - ((k & 1) ? Vec3{0} : drop), .065f, sign < 0, Bracing);
      }
    }
  }
}
}  // namespace

/// @brief 作業・搬送・太陽電池・管制の4基を、海をまたぐ4本の橋で結ぶ。
void AddOffshorePlatforms(Geometry& world, bool detailed)
{
  AddDeck(world, RobotDeck, 2.30f, 1.68f, detailed);
  AddDeck(world, MainDeck, 3.95f, 2.75f, detailed);
  AddDeck(world, SolarDeck, 2.70f, 2.00f, detailed);
  AddDeck(world, ControlDeck, 2.35f, 1.75f, detailed);

  AddBridge(world, {-4.35f, 1.21f, 3.27f}, {-1.60f, 1.35f, .96f}, .63f,
            detailed);
  AddBridge(world, {-4.35f, 1.21f, 4.95f}, {.05f, 1.35f, 3.20f}, .61f,
            detailed);
  AddBridge(world, {-3.90f, 1.23f, -4.46f}, {-.40f, 1.35f, -2.30f}, .61f,
            detailed);
  AddBridge(world, {5.20f, 1.43f, -3.90f}, {3.89f, 1.35f, -2.30f}, .60f,
            detailed);
}
}  // namespace samples::courtyard
