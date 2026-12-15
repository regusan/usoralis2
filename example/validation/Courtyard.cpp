#include "BmpWriter.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <span>
#include <string>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>
#include <usoralis/Renderer.hpp>

namespace courtyard
{
using namespace usoralis;
constexpr int Width = 400;
constexpr int Height = 256;
constexpr int MapWidth = 90;
constexpr int MapHeight = 70;
constexpr int MapSize = 128;
constexpr int InsetX = Width - MapWidth - 10;
constexpr int InsetY = 10;
constexpr int InsetOffset = InsetY * Width + InsetX;
constexpr float Pi = 3.14159265358979323846f;

constexpr uint32_t Sand = 0x9fa9bb;
constexpr uint32_t Brick = 0xc4a38a;
constexpr uint32_t Stone = 0xb3a692;
constexpr uint32_t Trim = 0xe3c5a5;
constexpr uint32_t Ground = 0x9a8d7d;
constexpr uint32_t Walk = 0xbbac95;
constexpr uint32_t Teal = 0x4c91a3;
constexpr uint32_t Actor = 0xcb6b4f;

/// @brief アプリが組み立てる頂点と面情報。
struct VertexIn
{
  Vec3 position, normal;
  uint32_t albedo;
};

/// @brief 影の参照にワールド座標を残す。
struct VertexOut
{
  Vec4 clipPosition;
  Vec3 world, normal;
  uint32_t albedo;
};

/// @brief 変換行列。
struct VertexUniform
{
  glm::mat4 viewProjection;
};

/// @brief 面材質は三角形内で一定。
struct FragmentIn
{
  Vec3 world;
  USORALIS_INTERPOLATION(Flat) Vec3 normal;
  USORALIS_INTERPOLATION(Flat) uint32_t albedo;
};

/// @brief ライトの投影と描画済みD16を参照する。
struct LightUniform
{
  glm::mat4 matrix;
  glm::mat3 normalMatrix;
  Vec3 direction, eye;
  std::span<const uint16_t> depth;
};

/// @brief 属性なしの単色パス。
struct Empty
{
};

/// @brief ダミーターゲットに書く色。
struct ConstantUniform
{
  Rgb565 color;
};

/// @brief 公開Drawから使うアプリのシェーダー。
VertexOut Transform(const VertexIn& in, const VertexUniform& uniform)
{
  return {uniform.viewProjection * Vec4{in.position, 1}, in.position, in.normal,
          in.albedo};
}

/// @brief 光源の深度パスで未使用の色を返す。
Rgb565 ConstantPixel(const Empty&, const ConstantUniform& uniform)
{
  return uniform.color;
}

/// @brief RGB888整数を展開する。
Vec3 Expand(uint32_t color)
{
  return {float((color >> 16) & 255u), float((color >> 8) & 255u),
          float(color & 255u)};
}

/// @brief マップは照明を使わず図形の色をそのまま出す。
Rgb565 MapPixel(const FragmentIn& in, const Empty&)
{
  const Vec3 Color = Expand(in.albedo);
  return {static_cast<uint8_t>(Color.r), static_cast<uint8_t>(Color.g),
          static_cast<uint8_t>(Color.b)};
}

/// @brief 光源のD16から簡単な2×2フィルタで影の割合を求める。
float Visibility(Vec3 world, Vec3 normal, float ndotl,
                 const LightUniform& uniform)
{
  const Vec4 Clip = uniform.matrix * Vec4{world, 1};
  const Vec3 Ndc = Vec3{Clip} / Clip.w;
  const Vec2 Map = Vec2{Ndc.x + 1.0f, 1.0f - Ndc.y} * (MapSize * 0.5f);
  if (Map.x < 0 || Map.y < 0 || Map.x >= MapSize - 1 || Map.y >= MapSize - 1 ||
      Ndc.z < -1.0f || Ndc.z > 1.0f)
  {
    return 1.0f;
  }
  const int X = static_cast<int>(Map.x), Y = static_cast<int>(Map.y);
  const Vec3 Plane = uniform.normalMatrix * normal;
  const float Bias = 110.0f + (1.0f - ndotl) * 220.0f;
  unsigned n = 0;
  for (int dy = 0; dy < 2; ++dy)
  {
    for (int dx = 0; dx < 2; ++dx)
    {
      const Vec2 Texel{static_cast<float>(X + dx) + 0.5f,
                       static_cast<float>(Y + dy) + 0.5f};
      const Vec2 Delta = (Texel - Map) * Vec2{2.0f / MapSize, -2.0f / MapSize};
      // 面のそのテクセル位置で比較し、斜面自身が作る縞を抑える。
      const float Correction =
          std::abs(Plane.z) > 0.00001f
              ? -(Plane.x * Delta.x + Plane.y * Delta.y) / Plane.z
              : 0.0f;
      const float Ref = (Ndc.z + Correction + 1.0f) * 32767.5f - Bias;
      n += Ref <=
           uniform.depth[static_cast<size_t>((Y + dy) * MapSize + X + dx)];
    }
  }
  return static_cast<float>(n) * 0.25f;
}

/// @brief 石や小物を拡散反射・影・距離フォグで描く。
Rgb565 CourtyardPixel(const FragmentIn& in, const LightUniform& uniform)
{
  const float Cosine = std::max(glm::dot(in.normal, uniform.direction), 0.0f);
  const float Sun =
      Cosine > 0.0f ? Visibility(in.world, in.normal, Cosine, uniform) : 0.0f;
  Vec3 color = Expand(in.albedo);
  if (in.albedo == Ground || in.albedo == Walk)
  {
    const int X = static_cast<int>(std::floor(in.world.x * 1.2f));
    const int Z = static_cast<int>(std::floor(in.world.z * 1.2f));
    const float U = in.world.x * 1.2f - std::floor(in.world.x * 1.2f);
    const float V = in.world.z * 1.2f - std::floor(in.world.z * 1.2f);
    color *=
        (U < 0.055f || V < 0.055f) ? 0.86f : (((X + Z) & 1) ? 0.94f : 1.0f);
  }
  color *=
      Vec3{0.48f, 0.52f, 0.60f} + Vec3{0.60f, 0.50f, 0.37f} * (Sun * Cosine);
  const float Fog = std::clamp(
      (glm::length(in.world - uniform.eye) - 7.0f) * 0.022f, 0.0f, 0.29f);
  color = glm::mix(color, Vec3{112, 157, 181}, Fog);
  color = glm::clamp(color, Vec3{0}, Vec3{255});
  return {static_cast<uint8_t>(color.r), static_cast<uint8_t>(color.g),
          static_cast<uint8_t>(color.b)};
}

constexpr auto Vertex = MakeVertexShader<Transform>();
constexpr auto Constant = MakePixelShader<ConstantPixel>();
constexpr auto Lit = MakePixelShader<CourtyardPixel>();
constexpr auto FlatMap = MakePixelShader<MapPixel>();

/// @brief 生成した面を固定長のSoAへまとめる。
struct Geometry
{
  static constexpr size_t MaxVertices = 4096;
  static constexpr size_t MaxIndices = 6144;
  Vec3 positions[MaxVertices];
  Vec3 normals[MaxVertices];
  uint32_t albedos[MaxVertices];
  uint16_t indices[MaxIndices];
  size_t vertexCount = 0, indexCount = 0;

  void Reset()
  {
    vertexCount = indexCount = 0;
  }

  /// @brief 法線と材質を各面に付けて四角形を追加する。
  void Quad(Vec3 a, Vec3 b, Vec3 c, Vec3 d, uint32_t color)
  {
    if (vertexCount + 4 > MaxVertices || indexCount + 6 > MaxIndices)
    {
      std::cerr << "面データの容量不足\n";
      std::exit(EXIT_FAILURE);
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
  void Box(Vec3 lo, Vec3 hi, uint32_t color)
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
  std::array<Stream, 3> Streams() const
  {
    return {SoA("position", positions), SoA("normal", normals),
            SoA("albedo", albedos)};
  }

  /// @brief 描画するインデックス範囲だけを渡す。
  Mesh View(std::span<const Stream> streams) const
  {
    return {streams, {indices, indexCount}, vertexCount};
  }
};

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

/// @brief 失敗をエラーコードとして報告する。
void Require(DrawResult result)
{
  if (result != DrawResult::Success)
  {
    std::cerr << "描画エラー: " << static_cast<int>(result) << '\n';
    std::exit(EXIT_FAILURE);
  }
}

/// @brief BMPの作成はホスト側だけで行う。
void Save(const char* name, std::span<const Rgb565> pixels)
{
  std::vector<usoralis::example::Rgb8> out;
  out.reserve(pixels.size());
  for (const Rgb565 Pixel : pixels)
  {
    out.push_back(
        {static_cast<uint8_t>(((Pixel.value >> 11) & 31u) * 255u / 31u),
         static_cast<uint8_t>(((Pixel.value >> 5) & 63u) * 255u / 63u),
         static_cast<uint8_t>((Pixel.value & 31u) * 255u / 31u)});
  }
  if (!usoralis::example::WriteBmp24(name, out, Width, Height))
  {
    std::cerr << "BMPを保存できない: " << name << '\n';
    std::exit(EXIT_FAILURE);
  }
}

}  // namespace courtyard

/// @brief 3つの時刻でカメラと人物・光源を動かす。
int main()
{
  using namespace courtyard;
  static Geometry world;
  static std::array<Rgb565, Width * Height> colorPixels;
  static std::array<uint16_t, Width * Height> eyeDepth;
  static std::array<Rgb565, MapSize * MapSize> dummyColor;
  static std::array<uint16_t, MapSize * MapSize> lightDepth;
  static RenderStorage<8192, 16> scratch;
  auto context = scratch.Context();
  const BufferView Frame{colorPixels, Width, Height, Width};
  const BufferView Inset{std::span{colorPixels}.subspan(InsetOffset), MapWidth,
                         MapHeight, Width};
  const DepthBufferView FrameDepth{eyeDepth, Width, Height, Width};
  const BufferView Dummy{dummyColor, MapSize, MapSize, MapSize};
  const DepthBufferView LightDepth{lightDepth, MapSize, MapSize, MapSize};
  constexpr ConstantUniform Black{{0, 0, 0}};
  constexpr VertexUniform Identity{glm::mat4{1}};
  constexpr Empty MapUniform{};
  Pipeline shadowPipeline, litPipeline, mapPipeline;
  constexpr std::array Times{0.0f, 0.42f, 0.84f};
  for (const float Time : Times)
  {
    const Vec3 ActorPosition{-0.64f + 1.15f * Time, 0, 1.05f - 2.2f * Time};
    const Vec3 Eye{0.7f - 2.3f * Time, 4.15f, 7.85f};
    const Vec3 Light{-5.75f + 8.5f * Time, 7.2f, 2.7f - 6.0f * Time};
    const VertexUniform Camera{
        glm::perspectiveRH_NO(glm::radians(57.0f), float(Width) / Height, 0.12f,
                              32.0f) *
        glm::lookAtRH(Eye, Vec3{0, 1.15f, -1.5f}, Vec3{0, 1, 0})};
    const VertexUniform ShadowView{
        glm::orthoRH_NO(-10.0f, 10.0f, -10.0f, 10.0f, 0.1f, 30.0f) *
        glm::lookAtRH(Light, Vec3{0, 0, -0.5f}, Vec3{0, 1, 0})};
    const LightUniform LightState{
        ShadowView.viewProjection,
        glm::transpose(glm::inverse(glm::mat3{ShadowView.viewProjection})),
        glm::normalize(Light - Vec3{0, 0, -0.5f}), Eye, lightDepth};
    for (int y = 0; y < Height; ++y)
    {
      const float T = static_cast<float>(y) / Height;
      const Rgb565 Sky{static_cast<uint8_t>(66 + 145 * T),
                       static_cast<uint8_t>(114 + 94 * T),
                       static_cast<uint8_t>(163 + 55 * T)};
      std::fill_n(colorPixels.begin() + y * Width, Width, Sky);
    }
    eyeDepth.fill(0xffffu);
    lightDepth.fill(0xffffu);
    BuildCourt(world, ActorPosition);
    const auto WorldStreams = world.Streams();
    const Mesh Scene = world.View(WorldStreams);
    const auto TriangleCount = Scene.indices.size() / 3;
    Require(
        PreparePipeline(shadowPipeline, Vertex(ShadowView), Constant(Black)));
    Require(PreparePipeline(litPipeline, Vertex(Camera), Lit(LightState)));
    MeshBinding binding;
    Require(BindMesh(binding, shadowPipeline, Scene));
    Require(Draw(context, shadowPipeline, binding, Vertex(ShadowView),
                 Constant(Black), Dummy, &LightDepth));
    Require(Draw(context, litPipeline, binding, Vertex(Camera), Lit(LightState),
                 Frame, &FrameDepth));
    if (std::count_if(eyeDepth.begin(), eyeDepth.end(),
                      [](uint16_t z)
                      {
                        return z != 0xffffu;
                      }) < 1000)
    {
      std::cerr << "中庭に有効な描画画素がない\n";
      return EXIT_FAILURE;
    }
    BuildMap(world, ActorPosition);
    const auto MapStreams = world.Streams();
    const Mesh Layout = world.View(MapStreams);
    Require(
        PreparePipeline(mapPipeline, Vertex(Identity), FlatMap(MapUniform)));
    Require(BindMesh(binding, mapPipeline, Layout));
    // ピッチは画面の400要素を維持し、その場で描く。
    Require(Draw(context, mapPipeline, binding, Vertex(Identity),
                 FlatMap(MapUniform), Inset));
    const std::string Name =
        "courtyard_" + std::to_string(static_cast<int>(Time * 100 + 0.5f)) +
        ".bmp";
    Save(Name.c_str(), colorPixels);
    std::cout << Name << ": " << TriangleCount << " triangles\n";
  }
  return EXIT_SUCCESS;
}
