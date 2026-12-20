#include "Geometry.hpp"
#include <cmath>
#include "Courtyard.hpp"

namespace samples::courtyard
{
constexpr float Pi = 3.14159265358979323846f;

constexpr uint32_t Sand = 0x9fa9bb;
constexpr uint32_t Brick = 0xc4a38a;
constexpr uint32_t Stone = 0xb3a692;
constexpr uint32_t Trim = 0xe3c5a5;
constexpr uint32_t Teal = 0x4c91a3;
constexpr uint32_t Actor = 0xcb6b4f;

void Geometry::Reset()
{
  vertexCount = indexCount = 0;
  full = false;
}

/// @brief 法線と材質を各面に付けて四角形を追加する。
void Geometry::Quad(Vec3 a, Vec3 b, Vec3 c, Vec3 d, uint32_t color)
{
  if (vertexCount + 4 > MaxVertices || indexCount + 6 > MaxIndices)
  {
    full = true;
    return;
  }
  const Vec3 Normal = glm::normalize(glm::cross(b - a, c - a));
  const unsigned Base = static_cast<unsigned>(vertexCount);
  for (const Vec3 VertexPosition : {a, b, c, d})
  {
    positions[vertexCount] = VertexPosition;
    normals[vertexCount] = Normal;
    albedos[vertexCount] = color;
    ++vertexCount;
  }
  for (const unsigned Offset : {0u, 1u, 2u, 0u, 2u, 3u})
  {
    indices[indexCount++] = static_cast<uint16_t>(Base + Offset);
  }
}

/// @brief 外向きの法線を持つ箱を追加する。
void Geometry::Box(Vec3 lo, Vec3 hi, uint32_t color)
{
  const Vec3 A{lo.x, lo.y, lo.z}, B{hi.x, lo.y, lo.z}, C{hi.x, lo.y, hi.z},
      D{lo.x, lo.y, hi.z}, E{lo.x, hi.y, lo.z}, F{hi.x, hi.y, lo.z},
      G{hi.x, hi.y, hi.z}, H{lo.x, hi.y, hi.z};
  Quad(A, B, C, D, color);
  Quad(E, H, G, F, color);
  Quad(A, E, F, B, color);
  Quad(B, F, G, C, color);
  Quad(C, G, H, D, color);
  Quad(D, H, E, A, color);
}

/// @brief 既存のメモリを指すストリームを組み立てる。
std::array<Stream, 3> Geometry::Streams() const
{
  return {SoA("position", positions), SoA("normal", normals),
          SoA("albedo", albedos)};
}

/// @brief 描画するインデックス範囲だけを渡す。
Mesh Geometry::View(std::span<const Stream> streams) const
{
  return {streams, {indices, indexCount}, vertexCount};
}

/// @brief 柱一組の間に、裏表・内側・外側が閉じた石造アーチを作る。
void Arch(Geometry& world, Vec3 center, Vec3 tangent, Vec3 normal, float inner,
          float outer, float thickness)
{
  constexpr int Segments = 12;
  const auto Point = [&](float angle, float r, float side)
  {
    return center + tangent * (std::cos(angle) * r) +
           Vec3{0, std::sin(angle) * r, 0} + normal * side;
  };
  for (int i = 0; i < Segments; ++i)
  {
    const float A = static_cast<float>(i) * Pi / Segments;
    const float B = static_cast<float>(i + 1) * Pi / Segments;
    const float Side = thickness * 0.5f;
    const Vec3 Aif = Point(A, inner, Side), Bif = Point(B, inner, Side),
               Aof = Point(A, outer, Side), Bof = Point(B, outer, Side),
               Aib = Point(A, inner, -Side), Bib = Point(B, inner, -Side),
               Aob = Point(A, outer, -Side), Bob = Point(B, outer, -Side);
    const uint32_t Color = (i % 3 == 1) ? Trim : Stone;
    world.Quad(Aif, Aof, Bof, Bif, Color);
    world.Quad(Bib, Bob, Aob, Aib, Color);
    world.Quad(Aif, Bif, Bib, Aib, Color);
    world.Quad(Bof, Aof, Aob, Bob, Color);
  }
}

/// @brief 柱、箱、架構と中庭の床を配置する。
void BuildCourt(Geometry& world, Vec3 actor)
{
  world.Reset();
  // 路面と中央の通路を同一平面の別領域にし、重複面を作らない。
  world.Quad({-5.7f, 0, 6.5f}, {-1.32f, 0, 6.5f}, {-1.32f, 0, -6.7f},
             {-5.7f, 0, -6.7f}, Ground);
  world.Quad({-1.32f, 0, 6.5f}, {1.32f, 0, 6.5f}, {1.32f, 0, -6.7f},
             {-1.32f, 0, -6.7f}, Walk);
  world.Quad({1.32f, 0, 6.5f}, {5.7f, 0, 6.5f}, {5.7f, 0, -6.7f},
             {1.32f, 0, -6.7f}, Ground);
  for (const float Side : {-1.0f, 1.0f})
  {
    const float X = Side * 3.05f, Wall = Side * 5.40f;
    world.Box({std::min(Wall - 0.18f, Wall + 0.18f), 0, -6.35f},
              {Wall + 0.18f, 3.45f, 5.5f}, Brick);
    world.Box({std::min(Wall - 0.24f, X - 0.19f), 0, -6.25f},
              {std::max(Wall + 0.24f, X + 0.19f), 0.16f, 4.15f}, Walk);
    for (int i = 0; i < 4; ++i)
    {
      const float Z = -5.65f + i * 2.75f;
      world.Box({X - 0.23f, 0.16f, Z - 0.23f}, {X + 0.23f, 0.28f, Z + 0.23f},
                Trim);
      world.Box({X - 0.16f, 0.28f, Z - 0.16f}, {X + 0.16f, 2.12f, Z + 0.16f},
                Stone);
      world.Box({X - 0.23f, 2.12f, Z - 0.23f}, {X + 0.23f, 2.30f, Z + 0.23f},
                Trim);
      world.Box({X - 0.15f, 2.30f, Z - 0.16f}, {X + 0.15f, 3.69f, Z + 0.16f},
                Stone);
      if (i < 3)
      {
        Arch(world, {X, 2.29f, Z + 1.375f}, {0, 0, Side}, {-Side, 0, 0}, 1.18f,
             1.40f, 0.32f);
      }
    }
    world.Box({X - 0.24f, 3.69f, -5.87f}, {X + 0.24f, 3.87f, 2.82f}, Trim);
    // 布は背面の壁から少し離し、柱や通路に重ねない。
    world.Box({Wall - Side * 0.25f - 0.024f, 1.12f, -1.75f},
              {Wall - Side * 0.25f + 0.024f, 2.75f, -0.7f}, Teal);
  }
  world.Box({-5.58f, 0, -6.65f}, {5.58f, 3.55f, -6.40f}, Brick);
  world.Box({-1.56f, 0, -6.36f}, {1.56f, 0.16f, -4.70f}, Stone);
  world.Box({-1.40f, 0.16f, -6.36f}, {1.40f, 0.32f, -5.06f}, Trim);
  world.Box({-1.25f, 0.32f, -6.36f}, {1.25f, 0.48f, -5.42f}, Stone);
  for (const float X : {-1.18f, 1.18f})
  {
    world.Box({X - 0.17f, 0.48f, -6.06f}, {X + 0.17f, 2.27f, -5.72f}, Trim);
  }
  Arch(world, {0, 2.27f, -5.89f}, {1, 0, 0}, {0, 0, 1}, 1.02f, 1.36f, 0.34f);
  world.Box({-0.59f, 0.48f, -6.37f}, {0.59f, 1.85f, -6.31f}, Teal);
  world.Box({actor.x - 0.30f, 0, actor.z - 0.30f},
            {actor.x + 0.30f, 0.94f, actor.z + 0.30f}, Actor);
  world.Box({actor.x - 0.31f, 0.94f, actor.z - 0.31f},
            {actor.x + 0.31f, 1.02f, actor.z + 0.31f}, Trim);
}

/// @brief ミニマップ用の投影平面に矩形を追加する。
void MapRect(Geometry& map, float x0, float y0, float x1, float y1,
             uint32_t color)
{
  map.Quad({x0, y0, 0}, {x1, y0, 0}, {x1, y1, 0}, {x0, y1, 0}, color);
}

/// @brief コートの通路、柱、プレイヤーの配置を描く。
void BuildMap(Geometry& map, Vec3 actor)
{
  map.Reset();
  MapRect(map, -1, -1, 1, 1, 0xe1c6a1);
  MapRect(map, -0.95f, -0.93f, 0.95f, 0.93f, 0x243c4f);
  MapRect(map, -0.23f, -0.74f, 0.23f, 0.75f, 0x617189);
  MapRect(map, -0.76f, 0.65f, 0.76f, 0.75f, 0x9a928c);
  for (const float X : {-0.62f, 0.62f})
  {
    MapRect(map, X - 0.06f, -0.55f, X + 0.06f, 0.68f, 0x516772);
    for (int i = 0; i < 4; ++i)
    {
      const float Y = 0.64f - static_cast<float>(i) * 0.315f;
      MapRect(map, X - 0.05f, Y - 0.064f, X + 0.05f, Y + 0.064f, 0xbcae9c);
    }
  }
  const float X = actor.x / 5.7f, Y = -actor.z / 7.5f;
  MapRect(map, X - 0.078f, Y - 0.092f, X + 0.078f, Y + 0.092f, 0xff9e69);
}

}  // namespace samples::courtyard
