#include "Geometry.hpp"

#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include "SurfaceMaterials.hpp"

namespace samples::courtyard
{
namespace
{
constexpr uint32_t Hull = 0x708995;
constexpr uint32_t ShadowSteel = 0x415664;
constexpr uint32_t Silver = 0xb7c9c9;
constexpr uint32_t Glass = 0x365866;
constexpr uint32_t Enamel = 0x3c9c98;
constexpr uint32_t Amber = 0xe0a25b;
constexpr uint32_t Rust = 0x9e6251;

/// @brief 底面が床か下の部品に密着する四角い段およびテーパーを作る。
void Stage(Geometry& g, Vec3 base, float w0, float d0, float w1, float d1,
           float height, uint32_t color)
{
  const Vec3 a = base + Vec3{-w0, 0, -d0}, b = base + Vec3{w0, 0, -d0},
             c = base + Vec3{w0, 0, d0}, d = base + Vec3{-w0, 0, d0};
  const Vec3 e = base + Vec3{-w1, height, -d1},
             f = base + Vec3{w1, height, -d1}, h = base + Vec3{-w1, height, d1},
             k = base + Vec3{w1, height, d1};
  g.Quad(a, e, f, b, color);
  g.Quad(b, f, k, c, color);
  g.Quad(c, k, h, d, color);
  g.Quad(d, h, e, a, color);
  g.Quad(e, h, k, f, color);
}

/// @brief 鋼製ブームと油圧シリンダー用の四角い断面をXY平面で傾ける。
void Boom(Geometry& g, Vec3 a, Vec3 b, float span, float thickness,
          uint32_t color)
{
  const Vec3 v = b - a;
  const Vec3 n = glm::normalize(Vec3{-v.y, v.x, 0}) * span;
  const Vec3 z{0, 0, thickness};
  g.Quad(a - n + z, b - n + z, b + n + z, a + n + z, color);
  g.Quad(a + n - z, b + n - z, b - n - z, a - n - z, color);
  g.Quad(a + n + z, b + n + z, b + n - z, a + n - z, color);
  g.Quad(a - n - z, b - n - z, b - n + z, a - n + z, color);
  g.Quad(b - n + z, b - n - z, b + n - z, b + n + z, color);
  g.Quad(a - n - z, a - n + z, a + n + z, a + n - z, color);
}

/// @brief 安全帯は近景でのみ加える。遠景では八角の圧力容器を四角に縮退する。
void Vessel(Geometry& g, Vec3 base, float radius, float height, bool detailed)
{
  if (!detailed)
  {
    Stage(g, base, radius, radius, radius * .8f, radius * .8f, height, Silver);
    return;
  }
  constexpr float Q = .70710678f;
  constexpr float X[8]{1, Q, 0, -Q, -1, -Q, 0, Q};
  constexpr float Z[8]{0, Q, 1, Q, 0, -Q, -1, -Q};
  Vec3 top[8];
  for (unsigned i = 0; i < 8; ++i)
  {
    const unsigned j = (i + 1) % 8;
    const Vec3 lo = base + Vec3{radius * X[i], 0, radius * Z[i]};
    const Vec3 next = base + Vec3{radius * X[j], 0, radius * Z[j]};
    const Vec3 shoulder{0, height - .13f, 0};
    top[i] = base + Vec3{radius * .72f * X[i], height, radius * .72f * Z[i]};
    const Vec3 tn =
        base + Vec3{radius * .72f * X[j], height, radius * .72f * Z[j]};
    g.Quad(lo, lo + shoulder, next + shoulder, next, Silver);
    g.Quad(lo + shoulder, top[i], tn, next + shoulder, Hull);
  }
  for (unsigned i = 1; i <= 5; i += 2)
  {
    g.Quad(top[0], top[i + 2], top[i + 1], top[i], Silver);
  }
}

/// @brief 鉄塔頂部の展望室と色の異なる点検デッキでシルエットを分ける。
void Refinery(Geometry& g, Vec3 o, bool detailed)
{
  Stage(g, o, .39f, .39f, .27f, .28f, 1.15f, ShadowSteel);
  Stage(g, o + Vec3{0, 1.15f, 0}, .245f, .25f, .22f, .23f, 1.69f, Hull);
  Stage(g, o + Vec3{0, 2.84f, 0}, .38f, .34f, .38f, .34f, .35f, Glass);
  if (detailed)
  {
    Stage(g, o + Vec3{0, 2.72f, 0}, .39f, .35f, .41f, .37f, .10f, Amber);
    Stage(g, o + Vec3{0, 3.19f, 0}, .40f, .36f, .32f, .30f, .10f, Silver);
    Stage(g, o + Vec3{0, 3.29f, 0}, .048f, .05f, .023f, .026f, .30f,
          ShadowSteel);
    // 点検側の縦配管は主柱の外に置き、平面の重なりを避ける。
    g.Box(o + Vec3{-.32f, .45f, .205f}, o + Vec3{-.25f, 2.71f, .29f}, Enamel);
  }
}

/// @brief 支点・ブーム・吊荷の間に空間を残し、縮小しても荷役機に見せる。
void Crane(Geometry& g, Vec3 o, bool detailed)
{
  Stage(g, o, .38f, .34f, .30f, .27f, .21f, ShadowSteel);
  Stage(g, o + Vec3{0, .21f, 0}, .22f, .21f, .15f, .16f, .67f, Hull);
  const Vec3 pivot = o + Vec3{0, .80f, 0};
  const Vec3 elbow = o + Vec3{.57f, 1.75f, 0};
  const Vec3 tip = o + Vec3{1.40f, 1.47f, 0};
  Boom(g, pivot, elbow, .105f, .12f, Silver);
  Boom(g, elbow, tip, .085f, .105f, Hull);
  g.Box(o + Vec3{1.145f, .57f, -.18f}, o + Vec3{1.655f, .86f, .18f},
        WithMaterial(Rust, SurfaceMaterial::Freight));
  // ワイヤを投影角に依存しない細い角柱にする。
  Stage(g, o + Vec3{1.40f, .86f, 0}, .026f, .026f, .026f, .026f, .62f,
        ShadowSteel);
  if (detailed)
  {
    g.Box(o + Vec3{-.34f, .65f, -.18f}, o + Vec3{-.05f, .94f, .18f}, Amber);
    Boom(g, o + Vec3{.065f, .48f, .136f}, o + Vec3{.40f, 1.36f, .136f}, .037f,
         .030f, Enamel);
  }
}

/// @brief 本体の寸法を変えず、近景だけに大型貨物コンテナの補強リブを足す。
void Freight(Geometry& g, Vec3 o, uint32_t color, bool detailed)
{
  Stage(g, o, .55f, .32f, .55f, .32f, .53f,
        WithMaterial(color, SurfaceMaterial::Freight));
  if (detailed)
  {
    for (const float x : {-.38f, -.19f, 0.f, .19f, .38f})
    {
      const Vec3 p = o + Vec3{x, .055f, .325f};
      g.Quad(p, p + Vec3{.035f, 0, 0}, p + Vec3{.035f, .41f, 0},
             p + Vec3{0, .41f, 0}, ShadowSteel);
    }
  }
}
}  // namespace

/// @brief 海上設備の主甲板。LOD に関係なく航路・吊荷と設備の位置は共有する。
void AddCargoMachinery(Geometry& world, Vec3 origin, bool detailed)
{
  Refinery(world, origin + Vec3{-.72f, 0, -1.08f}, detailed);
  Vessel(world, origin + Vec3{.40f, 0, -.90f}, .27f, 1.79f, detailed);
  Vessel(world, origin + Vec3{1.04f, 0, -.85f}, .25f, 1.59f, detailed);
  // 冷却水ポンプの青緑のマニホールドと共通ヘッダー。
  Stage(world, origin + Vec3{.61f, 0, -.25f}, .66f, .23f, .63f, .21f, .51f,
        Enamel);
  if (detailed)
  {
    for (const float x : {.40f, 1.04f})
    {
      world.Box(origin + Vec3{x - .058f, .35f, -.47f},
                origin + Vec3{x + .058f, .95f, -.35f}, Enamel);
      world.Box(origin + Vec3{x - .058f, .85f, -.78f},
                origin + Vec3{x + .058f, .95f, -.46f}, Enamel);
    }
  }
  Crane(world, origin + Vec3{2.65f, 0, 1.36f}, detailed);
  Freight(world, origin + Vec3{2.44f, 0, -1.65f}, Rust, detailed);
  Freight(world, origin + Vec3{2.49f, 0, -.91f}, Hull, detailed);
}
}  // namespace samples::courtyard
