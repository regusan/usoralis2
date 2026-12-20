#include "Geometry.hpp"
#include <cmath>
#include "Courtyard.hpp"

namespace samples::courtyard
{
constexpr float Pi = 3.14159265358979323846f;
constexpr uint32_t Frame = 0x2d434f;
constexpr uint32_t Steel = 0x6d858c;
constexpr uint32_t Silver = 0xb9cac6;
constexpr uint32_t Orange = 0xf2762e;
constexpr uint32_t Mint = 0x45c6a4;
constexpr uint32_t Teal = 0x4c91a3;
constexpr uint32_t Yellow = 0xf1c16b;
constexpr uint32_t Rust = 0x9f4c3b;
constexpr uint32_t Foam = 0x779da6;
constexpr uint32_t Sea = WithMaterial(0x2f6276, SurfaceMaterial::Sea);

void AddOffshorePlatforms(Geometry&, bool);
void AddCargoMachinery(Geometry&, Vec3, bool);
void AddSolarOutpost(Geometry&, Vec3, bool);
void AddControlOutpost(Geometry&, Vec3, bool);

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

/// @brief 工場床の塗装。深度比較で床と競合しない高さに置く。
void Mark(Geometry& world, float x, float y, float z, float width, float depth,
          float skew, uint32_t color)
{
  world.Quad({x, y, z}, {x + width, y, z}, {x + width + skew, y, z - depth},
             {x + skew, y, z - depth}, color);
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

/// @brief R-24の輪郭を簡略化し、肩・肘・手首を3つの剛体で描く。
void LoadingArm(Geometry& world, Vec3 base, float time, bool detailed)
{
  const Vec3 Base = base;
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
  if (detailed)
  {
    Bar(world, glm::mix(Shoulder, Elbow, .28f) + UpperStripe,
        glm::mix(Shoulder, Elbow, .72f) + UpperStripe, .056f, .027f, Yellow);
    Bar(world, glm::mix(Elbow, Wrist, .28f) + ForeStripe,
        glm::mix(Elbow, Wrist, .73f) + ForeStripe, .065f, .026f, Mint);
  }

  const Vec3 Axis{0, 0, 1};
  Drum(world, Shoulder, Axis, .26f, .46f, Frame, Steel);
  Drum(world, Elbow, Axis, .225f, .43f, Frame, Steel);
  Drum(world, Wrist, Axis, .155f, .38f, Frame, Steel);
  if (detailed)
  {
    for (const Vec3 Cap :
         {Shoulder + Vec3{0, 0, .245f}, Elbow + Vec3{0, 0, .230f},
          Wrist + Vec3{0, 0, .205f}})
    {
      Drum(world, Cap, Axis, .082f, .050f, Teal, Mint);
    }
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

/// @brief 係留船と小さな航跡を追加する。
void Barge(Geometry& world, Vec3 origin, bool detailed)
{
  constexpr std::array<Vec2, 6> Outline{Vec2{-.53f, 1.14f}, {.53f, 1.14f},
                                        {.53f, -.80f},      {.28f, -1.25f},
                                        {-.28f, -1.25f},    {-.53f, -.80f}};
  std::array<Vec3, 6> top, keel;
  for (size_t i = 0; i < Outline.size(); ++i)
  {
    top[i] = origin + Vec3{Outline[i].x, .40f, Outline[i].y};
    keel[i] = origin + Vec3{Outline[i].x * .82f, -.09f, Outline[i].y * .94f};
  }
  for (size_t i = 0; i < top.size(); ++i)
  {
    const auto Next = (i + 1) % top.size();
    world.Quad(keel[i], keel[Next], top[Next], top[i], Frame);
  }
  world.Quad(top[0], top[1], top[2], top[5], Steel);
  world.Quad(top[5], top[2], top[3], top[4], Steel);
  world.Box(origin + Vec3{-.34f, .40f, .52f}, origin + Vec3{.34f, .90f, .99f},
            Silver);
  world.Box(origin + Vec3{-.37f, .88f, .49f}, origin + Vec3{.37f, .99f, 1.01f},
            Teal);
  world.Box(origin + Vec3{-.37f, .40f, -.61f}, origin + Vec3{.08f, .67f, .31f},
            Rust);
  if (detailed)
  {
    world.Box(origin + Vec3{.11f, .40f, -.75f}, origin + Vec3{.38f, .69f, .21f},
              Teal);
    world.Box(origin + Vec3{-.056f, .99f, .71f},
              origin + Vec3{.022f, 1.34f, .79f}, Frame);
  }
  world.Quad(origin + Vec3{-.63f, .040f, 1.21f},
             origin + Vec3{-.51f, .040f, 1.21f},
             origin + Vec3{-.83f, .040f, 2.01f},
             origin + Vec3{-1.03f, .040f, 2.12f}, Foam);
  world.Quad(origin + Vec3{.51f, .042f, 1.21f},
             origin + Vec3{.64f, .042f, 1.21f},
             origin + Vec3{1.02f, .042f, 2.12f},
             origin + Vec3{.82f, .042f, 2.01f}, Foam);
}

/// @brief 海上設備の外縁に控えめな防波堤ブロックを配置する。
void Breakwater(Geometry& world)
{
  for (int i = 0; i < 5; ++i)
  {
    const float Z = -5.40f + .60f * static_cast<float>(i);
    const float X = 9.36f + .30f * static_cast<float>(i);
    world.Box({X - .14f, -.13f, Z - .26f}, {X + .52f, .52f, Z + .26f},
              (i % 2 == 0) ? Silver : Steel);
  }
  for (int i = 0; i < 4; ++i)
  {
    const float X = -6.18f + .58f * static_cast<float>(i);
    world.Box({X, -.16f, -8.67f}, {X + .50f, .43f, -8.12f}, Steel);
  }
}

/// @brief 投影上の大きさが同程度の機器群は、描画前に装飾面を省く。
bool UseDetail(const CameraState& camera, Vec3 point, float radius, Detail mode)
{
  if (mode != Detail::Adaptive)
  {
    return mode == Detail::Full;
  }
  const float Depth = -(camera.view * Vec4{point, 1.0f}).z;
  return Depth > 0 &&
         (camera.projection[1][1] * radius * camera.height / Depth) >=
             (camera.height <= 240 ? .2625f : .290625f) * camera.height;
}

unsigned BuildCourt(Geometry& world, const CameraState& camera, float time,
                    Detail mode)
{
  world.Reset();
  const bool Platforms = UseDetail(camera, MainDeck, 3.6f, mode);
  const bool Robot = UseDetail(camera, RobotDeck, 2.75f, mode);
  const bool Cargo = UseDetail(camera, MainDeck, 2.9f, mode);
  const bool Solar = UseDetail(camera, SolarDeck, 2.65f, mode);
  const bool Control = UseDetail(camera, ControlDeck, 2.50f, mode);
  constexpr float SeaExtent = 76;
  world.Quad({-SeaExtent, 0, SeaExtent}, {SeaExtent, 0, SeaExtent},
             {SeaExtent, 0, -SeaExtent}, {-SeaExtent, 0, -SeaExtent}, Sea);
  AddOffshorePlatforms(world, Platforms);
  AddCargoMachinery(world, MainDeck, Cargo);
  AddSolarOutpost(world, SolarDeck, Solar);
  AddControlOutpost(world, ControlDeck, Control);
  LoadingArm(world, RobotDeck + Vec3{-.66f, .024f, .28f}, time, Robot);
  for (int i = 0; i < 6; ++i)
  {
    Mark(world, RobotDeck.x - .99f + .32f * static_cast<float>(i),
         RobotDeck.y + .026f, RobotDeck.z + 1.04f, .12f, .19f, .10f, Yellow);
  }
  for (int i = 0; i < 7; ++i)
  {
    Mark(world, MainDeck.x - 2.50f + .47f * static_cast<float>(i),
         MainDeck.y + .024f, MainDeck.z + 1.92f, .15f, .16f, .085f, Yellow);
  }
  Barge(world, {-9.83f, 0, 2.02f}, Robot);
  Barge(world, {7.83f, 0, 4.35f}, Platforms);
  Breakwater(world);
  return static_cast<unsigned>(Platforms) |
         (static_cast<unsigned>(Robot) << 1u) |
         (static_cast<unsigned>(Cargo) << 2u) |
         (static_cast<unsigned>(Solar) << 3u) |
         (static_cast<unsigned>(Control) << 4u);
}

}  // namespace samples::courtyard
