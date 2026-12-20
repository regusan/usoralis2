#include "Geometry.hpp"
#include "SurfaceMaterials.hpp"

namespace samples::courtyard
{
namespace
{
constexpr uint32_t Frame = 0x435966;
constexpr uint32_t Sheet = WithMaterial(0xb1bfbd, SurfaceMaterial::Wall);
constexpr uint32_t Glazing = WithMaterial(0x3c8391, SurfaceMaterial::Glazing);
constexpr uint32_t Beacon = 0xffa45a;

/// @brief 甲板の上だけから見える四角い柱。上端を絞って鋼板の傾斜を表す。
void Tier(Geometry& world, Vec3 base, float lowerX, float lowerZ, float upperX,
          float upperZ, float height, uint32_t color, bool cap = true)
{
  const Vec3 a = base + Vec3{-lowerX, 0, -lowerZ};
  const Vec3 b = base + Vec3{lowerX, 0, -lowerZ};
  const Vec3 c = base + Vec3{lowerX, 0, lowerZ};
  const Vec3 d = base + Vec3{-lowerX, 0, lowerZ};
  const Vec3 e = base + Vec3{-upperX, height, -upperZ};
  const Vec3 f = base + Vec3{upperX, height, -upperZ};
  const Vec3 g = base + Vec3{upperX, height, upperZ};
  const Vec3 h = base + Vec3{-upperX, height, upperZ};
  world.Quad(a, e, f, b, color);
  world.Quad(b, f, g, c, color);
  world.Quad(c, g, h, d, color);
  world.Quad(d, h, e, a, color);
  if (cap)
  {
    world.Quad(e, h, g, f, color);
  }
}

/// @brief 太陽電池の傾斜面。セル間の目地は下のフレームが見える隙間。
void SolarWing(Geometry& world, Vec3 origin, bool detailed)
{
  const auto corner = [&](float x, float z, float lift)
  {
    return origin + Vec3{x, 0.39f - 0.25f * z + lift, z};
  };
  const auto face =
      [&](float x0, float x1, float z0, float z1, float lift, uint32_t color)
  {
    world.Quad(corner(x0, z0, lift), corner(x0, z1, lift), corner(x1, z1, lift),
               corner(x1, z0, lift), color);
  };
  constexpr float W = 0.95f, D = 0.75f;
  face(-W, W, -D, D, 0.0f,
       detailed ? 0x778a99 : WithMaterial(0x344e7d, SurfaceMaterial::Solar));
  world.Quad(corner(-W, D, -0.08f), corner(W, D, -0.08f), corner(W, D, 0),
             corner(-W, D, 0), Frame);
  Tier(world, origin, 0.14f, 0.32f, 0.11f, 0.27f, 0.38f, Frame, false);
  if (!detailed)
  {
    return;
  }
  constexpr uint32_t Cell[] = {0x27477b, 0x395989, 0x31537e, 0x304b71};
  for (int row = 0; row < 2; ++row)
  {
    for (int col = 0; col < 4; ++col)
    {
      constexpr float HalfGap = 0.015f;
      const float left = -W + col * (W / 2);
      const float back = -D + row * D;
      face(left + HalfGap, left + W / 2 - HalfGap, back + HalfGap,
           back + D - HalfGap, 0.018f,
           WithMaterial(Cell[(row + col) % 4], SurfaceMaterial::Solar));
    }
  }
}
}  // namespace

/// @brief 太陽電池を左右に分け、奥の作業塔は遠景でも輪郭を残す。
void AddSolarOutpost(Geometry& world, Vec3 origin, bool detailed)
{
  SolarWing(world, origin + Vec3{-1.04f, 0, 0.38f}, detailed);
  SolarWing(world, origin + Vec3{1.04f, 0, 0.38f}, detailed);
  const Vec3 tower = origin + Vec3{-0.18f, 0, -0.86f};
  Tier(world, tower, 0.44f, 0.39f, 0.19f, 0.19f, 1.26f, Frame);
  Tier(world, tower + Vec3{0, 1.26f, 0}, 0.33f, 0.27f, 0.27f, 0.22f, 0.31f,
       Glazing);
  Tier(world, tower + Vec3{0, 1.57f, 0}, 0.33f, 0.28f, 0.32f, 0.27f, 0.08f,
       Sheet);
  if (detailed)
  {
    Tier(world, tower + Vec3{0, 0.82f, 0}, 0.38f, 0.31f, 0.36f, 0.30f, 0.06f,
         Sheet);
    Tier(world, tower + Vec3{-0.13f, 1.65f, 0}, 0.037f, 0.037f, 0.025f, 0.025f,
         0.34f, Frame);
    Tier(world, origin + Vec3{1.31f, 0, -0.90f}, 0.40f, 0.28f, 0.36f, 0.24f,
         0.39f, Sheet);
  }
}

/// @brief 連続窓・張り出した庇・通信マストで、遠景にも読める管制所を作る。
void AddControlOutpost(Geometry& world, Vec3 origin, bool detailed)
{
  const Vec3 cabin = origin + Vec3{0.12f, 0, -0.04f};
  Tier(world, cabin, 1.28f, 0.66f, 1.20f, 0.62f, 0.62f,
       WithMaterial(0x87999f, SurfaceMaterial::Wall));
  Tier(world, cabin + Vec3{0, 0.62f, 0}, 1.17f, 0.58f, 1.27f, 0.65f, 0.29f,
       Glazing);
  Tier(world, cabin + Vec3{0, 0.91f, 0}, 1.36f, 0.73f, 1.30f, 0.69f, 0.12f,
       Sheet);
  const Vec3 mast = cabin + Vec3{-0.72f, 1.03f, -0.13f};
  Tier(world, mast, 0.15f, 0.13f, 0.05f, 0.05f, 1.15f, Frame);
  if (detailed)
  {
    Tier(world, mast + Vec3{0, 0.78f, 0}, 0.24f, 0.055f, 0.24f, 0.055f, 0.06f,
         Sheet);
    Tier(world, mast + Vec3{0, 1.15f, 0}, 0.048f, 0.048f, 0.04f, 0.04f, 0.12f,
         Beacon);
    Tier(world, cabin + Vec3{0.70f, 1.03f, 0.05f}, 0.32f, 0.25f, 0.20f, 0.17f,
         0.24f, 0x687c86);
    for (float x : {-0.64f, 0.0f, 0.64f})
    {
      world.Quad(cabin + Vec3{x - 0.025f, 0.62f, 0.586f},
                 cabin + Vec3{x + 0.025f, 0.62f, 0.586f},
                 cabin + Vec3{x + 0.025f, 0.91f, 0.656f},
                 cabin + Vec3{x - 0.025f, 0.91f, 0.656f}, Frame);
    }
  }
}
}  // namespace samples::courtyard
