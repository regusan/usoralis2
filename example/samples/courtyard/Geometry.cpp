#include "Geometry.hpp"
#include <cmath>
#include "Courtyard.hpp"

namespace samples::courtyard
{
constexpr float Pi = 3.14159265358979323846f;

constexpr uint32_t Sand = 0x9fa9bb;
constexpr uint32_t Brick = 0x89959a;
constexpr uint32_t Stone = 0xaaa292;
constexpr uint32_t Trim = 0xe3c5a5;
constexpr uint32_t Teal = 0x4c91a3;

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
  constexpr int Segments = 10;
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

constexpr uint32_t Frame = 0x2d434f;
constexpr uint32_t Steel = 0x6d858c;
constexpr uint32_t Silver = 0xb9cac6;
constexpr uint32_t Orange = 0xf2762e;
constexpr uint32_t Mint = 0x45c6a4;
constexpr uint32_t Yellow = 0xf1c16b;
constexpr uint32_t Rust = 0x9f4c3b;
constexpr Vec3 RobotOrigin{-0.75f, 0.13f, -0.58f};

/// @brief 工場床の塗装。深度比較で床と競合しない高さに置く。
void Mark(Geometry& world, float x, float z, float width, float depth,
          float skew, uint32_t color)
{
  constexpr float Y = 0.024f;
  world.Quad({x, Y, z}, {x + width, Y, z}, {x + width + skew, Y, z - depth},
             {x + skew, Y, z - depth}, color);
}

/// @brief XY平面の両端を指定して作る細い角材。
void Bar(Geometry& world, Vec3 a, Vec3 b, float width, float depth,
         uint32_t color)
{
  const Vec3 Delta = b - a;
  const Vec3 Side = glm::normalize(Vec3{Delta.y, -Delta.x, 0}) * (width * 0.5f);
  const Vec3 Edge{0, 0, depth * 0.5f};
  const Vec3 A = a - Side - Edge, B = a + Side - Edge, C = b + Side - Edge,
             D = b - Side - Edge;
  world.Quad(D, C, B, A, color);
  world.Quad(A + Edge * 2.0f, B + Edge * 2.0f, C + Edge * 2.0f, D + Edge * 2.0f,
             color);
  world.Quad(A, B, B + Edge * 2.0f, A + Edge * 2.0f, color);
  world.Quad(B, C, C + Edge * 2.0f, B + Edge * 2.0f, color);
  world.Quad(C, D, D + Edge * 2.0f, C + Edge * 2.0f, color);
  world.Quad(D, A, A + Edge * 2.0f, D + Edge * 2.0f, color);
}

/// @brief 8角形の回転台・丁番。ふたを退化三角形なしで閉じる。
void Drum(Geometry& world, Vec3 center, Vec3 axis, float radius, float depth,
          uint32_t sideColor, uint32_t capColor)
{
  constexpr std::array<float, 8> Cos{1,  0.70710678f,  0, -0.70710678f,
                                     -1, -0.70710678f, 0, 0.70710678f};
  const Vec3 Offset = axis * (depth * 0.5f);
  const Vec3 Up = glm::cross(axis, Vec3{1, 0, 0});
  std::array<Vec3, 8> ring;
  for (std::size_t i = 0; i < ring.size(); ++i)
  {
    ring[i] = center + radius * (Vec3{Cos[i], 0, 0} + Up * Cos[(i + 6) % 8]);
  }
  for (std::size_t i = 0; i < ring.size(); ++i)
  {
    const auto Next = (i + 1) % 8;
    world.Quad(ring[i] - Offset, ring[Next] - Offset, ring[Next] + Offset,
               ring[i] + Offset, sideColor);
  }
  for (std::size_t i = 1; i < 6; i += 2)
  {
    world.Quad(ring[0] + Offset, ring[i] + Offset, ring[i + 1] + Offset,
               ring[i + 2] + Offset, capColor);
    world.Quad(ring[i + 2] - Offset, ring[i + 1] - Offset, ring[i] - Offset,
               ring[0] - Offset, sideColor);
  }
}

/// @brief 波板の前面は色で表現し、固定ストリームの使用量を抑える。
void Cargo(Geometry& world, Vec3 lo, Vec3 hi, uint32_t paint)
{
  world.Box(lo, hi, paint);
  const float Width = hi.x - lo.x, Height = hi.y - lo.y;
  const float Front = hi.z + 0.018f;  // 表面から離して深度のちらつきを防ぐ。
  for (int rib = 1; rib < 7; ++rib)
  {
    const float X = lo.x + Width * static_cast<float>(rib) / 7.0f;
    world.Quad({X, lo.y + 0.10f, Front}, {X + 0.036f, lo.y + 0.10f, Front},
               {X + 0.036f, hi.y - 0.14f, Front}, {X, hi.y - 0.14f, Front},
               Frame);
  }
  world.Box({lo.x - 0.033f, lo.y, Front - 0.055f},
            {hi.x + 0.033f, lo.y + 0.085f, Front + 0.020f}, Frame);
  world.Box({lo.x - 0.030f, hi.y - 0.10f, Front - 0.052f},
            {hi.x + 0.030f, hi.y, Front + 0.028f}, Steel);
  const float X = lo.x + Width * 0.18f;
  const float Y = lo.y + Height * 0.68f;
  const float Z = Front + 0.025f;
  world.Quad({X, Y, Z}, {X + 0.25f, Y, Z}, {X + 0.25f, Y + 0.082f, Z},
             {X, Y + 0.082f, Z}, Yellow);
}

/// @brief R-24の輪郭を簡略化し、肩・肘・手首を3つの剛体で描く。
void LoadingArm(Geometry& world, float time)
{
  const Vec3 Base = RobotOrigin;
  const Vec3 Shoulder = Base + Vec3{0, 0.57f, 0};
  const float Lift = std::sin(time * Pi);
  const Vec3 Elbow = Shoulder + Vec3{0.46f - 0.19f * Lift, 1.03f, 0};
  const Vec3 Wrist = Elbow + Vec3{0.93f, -0.36f + 0.58f * Lift, 0};
  const Vec3 Palm = Wrist + Vec3{0.21f, -0.17f + 0.18f * Lift, 0};
  world.Box(Base + Vec3{-0.51f, 0, -0.42f}, Base + Vec3{0.51f, 0.11f, 0.42f},
            Frame);
  Drum(world, Base + Vec3{0, 0.24f, 0}, {0, 1, 0}, 0.43f, 0.27f, Steel, Silver);
  world.Box(Base + Vec3{-0.31f, 0.36f, -0.24f},
            Base + Vec3{0.31f, 0.59f, 0.24f}, Orange);
  Bar(world, Shoulder, Elbow, 0.41f, 0.36f, Orange);
  Bar(world, Elbow, Wrist, 0.27f, 0.31f, Silver);
  const Vec3 UpperStripe{0, 0, .19f}, ForeStripe{0, 0, .167f};
  Bar(world, glm::mix(Shoulder, Elbow, .28f) + UpperStripe,
      glm::mix(Shoulder, Elbow, .72f) + UpperStripe, .056f, .027f, Yellow);
  Bar(world, glm::mix(Elbow, Wrist, .28f) + ForeStripe,
      glm::mix(Elbow, Wrist, .73f) + ForeStripe, .065f, .026f, Mint);

  const Vec3 Axis{0, 0, 1};
  Drum(world, Shoulder, Axis, .26f, .46f, Frame, Steel);
  Drum(world, Elbow, Axis, .225f, .43f, Frame, Steel);
  Drum(world, Wrist, Axis, .155f, .38f, Frame, Steel);
  for (const Vec3 Cap : {Shoulder + Vec3{0, 0, .245f},
                         Elbow + Vec3{0, 0, .230f}, Wrist + Vec3{0, 0, .205f}})
  {
    Drum(world, Cap, Axis, .082f, .050f, Teal, Mint);
  }
  Bar(world, Wrist, Palm, .19f, .24f, Frame);
  for (const float Side : {-1.0f, 1.0f})
  {
    const Vec3 Root = Palm + Vec3{0, Side * .10f, 0};
    const Vec3 Knuckle = Root + Vec3{.19f, Side * (.08f - .04f * Lift), 0};
    const Vec3 Tip = Knuckle + Vec3{.14f, -Side * .053f, 0};
    Bar(world, Root, Knuckle, .096f, .17f, Orange);
    Bar(world, Knuckle, Tip, .086f, .15f, Frame);
  }
}

/// @brief 奥の搬入口、両脇の荷物と可動台車で中庭を作業場にする。
void Workshop(Geometry& world, Vec3 cart, float time)
{
  Cargo(world, {-2.69f, 0.16f, 1.34f}, {-1.56f, 1.13f, 2.49f}, Teal);
  Cargo(world, {1.63f, 0.16f, -3.39f}, {2.69f, 1.21f, -2.20f}, Rust);
  Cargo(world, {1.82f, 0.16f, 2.26f}, {2.64f, .77f, 3.19f}, Teal);
  world.Box({-1.45f, 0, -1.62f}, {0.09f, .13f, .25f}, Steel);
  world.Box({cart.x - .32f, .05f, cart.z - .37f},
            {cart.x + .32f, .15f, cart.z + .37f}, Frame);
  Cargo(world, {cart.x - .27f, .15f, cart.z - .31f},
        {cart.x + .27f, .63f, cart.z + .31f}, Rust);
  for (const float Side : {-1.0f, 1.0f})
  {
    const float X = 2.31f * Side;
    world.Box({X - .09f, 0, -4.01f}, {X + .09f, 3.32f, -3.81f}, Frame);
    Bar(world, {X, 2.24f, -3.91f}, {X - Side * .95f, 3.03f, -3.91f}, .11f, .15f,
        Steel);
    Mark(world, Side * 1.32f, 5.93f, .072f, 4.18f, 0, Yellow);
  }
  world.Box({-2.42f, 3.03f, -4.02f}, {2.42f, 3.34f, -3.80f}, Frame);
  world.Box({-2.42f, 3.30f, -3.78f}, {2.42f, 3.36f, -3.74f}, Steel);
  world.Box({-2.42f, 3.64f, -3.78f}, {2.42f, 3.70f, -3.74f}, Steel);
  for (const float X : {-2.36f, -1.18f, 0.0f, 1.18f, 2.36f})
  {
    world.Box({X - .036f, 3.33f, -3.78f}, {X + .036f, 3.66f, -3.74f}, Steel);
  }
  world.Box({-0.83f, 3.07f, -3.76f}, {0.83f, 3.31f, -3.73f}, Teal);
  world.Box({-0.79f, 3.09f, -3.72f}, {-0.60f, 3.29f, -3.70f}, Yellow);
  for (int i = 0; i < 7; ++i)
  {
    Mark(world, -1.25f + .34f * i, 3.40f, .145f, .33f, .16f, Yellow);
  }
  LoadingArm(world, time);
}

/// @brief 柱、荷物、架構と作業場の床を配置する。
void BuildCourt(Geometry& world, Vec3 cart, float time)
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
  Workshop(world, cart, time);
}

/// @brief ミニマップ用の投影平面に矩形を追加する。
void MapRect(Geometry& map, float x0, float y0, float x1, float y1,
             uint32_t color)
{
  map.Quad({x0, y0, 0}, {x1, y0, 0}, {x1, y1, 0}, {x0, y1, 0}, color);
}

/// @brief 工場の搬入口、ロボット、台車の現在位置を描く。
void BuildMap(Geometry& map, Vec3 cart)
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
  MapRect(map, -0.41f, 0.46f, 0.41f, 0.52f, 0x83b8b4);
  MapRect(map, -0.26f, -0.04f, 0.22f, 0.20f, 0x4f7480);
  const float RobotX = RobotOrigin.x / 5.7f, RobotY = -RobotOrigin.z / 7.5f;
  MapRect(map, RobotX - .06f, RobotY - .065f, RobotX + .06f, RobotY + .065f,
          Orange);
  const float X = cart.x / 5.7f, Y = -cart.z / 7.5f;
  MapRect(map, X - 0.053f, Y - 0.065f, X + 0.053f, Y + 0.065f, Yellow);
}

}  // namespace samples::courtyard
