#include <usoralis/Renderer.hpp>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <glm/geometric.hpp>
#include <span>
#include <vector>

#include "BmpWriter.hpp"

namespace app_deferred
{
using namespace usoralis;

constexpr int Width = 512, Height = 320;
constexpr std::size_t Pixels = Width * Height;
constexpr Color Background{17, 24, 36};
constexpr uint32_t Coral = 0xa1c00401u;
constexpr uint32_t Cyan = 0x88450222u;
constexpr uint32_t Gold = 0xe3100803u;

struct Empty
{
};
struct Input
{
  Vec3 position;
  Vec3 normal;
  uint32_t id;
};
struct VertexOut
{
  Vec4 clipPosition;
  Vec3 normal;
  uint32_t id;
};
struct Surface
{
  USORALIS_INTERPOLATION(NoPerspective) Vec3 normal;
  USORALIS_INTERPOLATION(Flat) uint32_t id;
};

/// @brief 法線とIDを1画素のG-bufferにまとめる。
struct GPixel
{
  Vec3 normal;
  uint32_t id;
};

VertexOut Vertex(const Input& in, const Empty&)
{
  return {{in.position, 1}, in.normal, in.id};
}
Color IdColor(uint32_t id)
{
  switch (id)
  {
    case Coral:
      return {250, 101, 124};
    case Cyan:
      return {72, 224, 229};
    case Gold:
      return {255, 206, 91};
    default:
      return Background;
  }
}
/// @brief ForwardとDeferredの両方で使うライティング。
Color Shade(const GPixel& pixel)
{
  if (pixel.id == 0)
  {
    return Background;
  }
  const Vec3 L = glm::normalize(Vec3{-0.4f, .7f, -1.0f});
  const float Light = .2f + .8f * std::max(0.0f, glm::dot(pixel.normal, L));
  const Color Albedo = IdColor(pixel.id);
  return {static_cast<uint8_t>(Albedo.r * Light),
          static_cast<uint8_t>(Albedo.g * Light),
          static_cast<uint8_t>(Albedo.b * Light)};
}
GPixel Store(const Surface& in, const Empty&)
{
  return {glm::normalize(in.normal), in.id};
}
Color Forward(const Surface& in, const Empty& uniform)
{
  return Shade(Store(in, uniform));
}
uint32_t ObjectId(const Surface& in, const Empty&)
{
  return in.id;
}

/// @brief デモ用の面と固定長SoAを用意する。
struct Geometry
{
  static constexpr int Vertices = 54;
  Vec3 positions[Vertices];
  Vec3 normals[Vertices];
  uint32_t ids[Vertices];
  uint16_t indices[Vertices];
  int used = 0;

  /// @brief 色付きの凸多面体を独立した面として追加する。
  void Gem(Vec2 center, Vec2 scale, float front, uint32_t id)
  {
    constexpr int Sides = 6;
    const Vec2 Outline[Sides]{{-.7f, .8f},   {.6f, .8f}, {1, .1f},
                              {.35f, -.92f}, {-.4f, -1}, {-1, -.15f}};
    const Vec3 Tip{center + Vec2{-.12f, .08f} * scale, front - .24f};
    for (int i = 0; i < Sides; ++i)
    {
      const Vec3 A{center + Outline[i] * scale, front};
      const Vec3 B{center + Outline[(i + 1) % Sides] * scale, front};
      const Vec3 N = glm::normalize(glm::cross(A - Tip, B - Tip));
      for (const Vec3 P : {Tip, A, B})
      {
        positions[used] = P;
        normals[used] = N;
        ids[used] = id;
        indices[used] = static_cast<uint16_t>(used);
        ++used;
      }
    }
  }
};

template <class Pixel>
bool Render(const Mesh& mesh, BoundPixelShader<Pixel> ps,
            std::array<Pixel, Pixels>& output,
            std::array<uint16_t, Pixels>& depth)
{
  depth.fill(0xffff);
  static RenderStorage<8192, 16> storage;
  auto context = storage.Context();
  const Empty Uniform{};
  const auto Vs = MakeVertexShader<Vertex>()(Uniform);
  Pipeline pipeline;
  MeshBinding binding;
  const DepthBufferView Depth{depth, Width, Height, Width};
  return PreparePipeline(pipeline, Vs, ps) == DrawResult::Success &&
         BindMesh(binding, pipeline, mesh) == DrawResult::Success &&
         Draw(context, pipeline, binding, Vs, ps,
              BufferView{output, Width, Height, Width},
              &Depth) == DrawResult::Success;
}

bool Save(const char* path, const std::array<Color, Pixels>& pixels)
{
  std::vector<example::Rgb8> image;
  image.reserve(pixels.size());
  for (const auto& pixel : pixels)
  {
    image.push_back({pixel.r, pixel.g, pixel.b});
  }
  return example::WriteBmp24(path, image, Width, Height).has_value();
}
}  // namespace app_deferred

int main()
{
  using namespace app_deferred;
  Geometry geometry;
  // 奥→手前→その中間の順で描き、描画順ではなく深度でIDが決まる。
  geometry.Gem({-.37f, .15f}, {.44f, .65f}, .38f, Coral);
  geometry.Gem({.32f, .12f}, {.49f, .57f}, -.26f, Cyan);
  geometry.Gem({-.03f, -.31f}, {.34f, .44f}, .06f, Gold);
  const Stream Streams[] = {SoA("position", geometry.positions),
                            SoA("normal", geometry.normals),
                            SoA("id", geometry.ids)};
  const Mesh Scene{Streams, std::span{geometry.indices}.first(geometry.used),
                   static_cast<std::size_t>(geometry.used)};
  const Empty Uniform{};

  static std::array<GPixel, Pixels> gBuffer{};
  static std::array<uint32_t, Pixels> pick{};
  static std::array<uint16_t, Pixels> depth{}, gDepth{};
  static std::array<Color, Pixels> forward, deferred, normalDebug, idDebug;
  static std::array<Color, Pixels> depthDebug, selection;
  forward.fill(Background);
  if (!Render(Scene, MakePixelShader<Forward>()(Uniform), forward, depth) ||
      !Render(Scene, MakePixelShader<Store>()(Uniform), gBuffer, gDepth) ||
      !Render(Scene, MakePixelShader<ObjectId>()(Uniform), pick, depth))
  {
    std::fputs("描画に失敗しました\n", stderr);
    return EXIT_FAILURE;
  }

  std::size_t mismatched = 0;
  std::array<std::size_t, 3> visible{};
  for (std::size_t i = 0; i < Pixels; ++i)
  {
    const auto& g = gBuffer[i];
    deferred[i] = Shade(g);
    idDebug[i] = IdColor(pick[i]);
    normalDebug[i] = Background;
    depthDebug[i] = Background;
    if (g.id != 0)
    {
      const auto Level = static_cast<uint8_t>(255 - (gDepth[i] >> 8));
      depthDebug[i] = {Level, Level, Level};
      const Vec3 Encoded = (g.normal * .5f + .5f) * 255.0f;
      normalDebug[i] = {static_cast<uint8_t>(Encoded.x),
                        static_cast<uint8_t>(Encoded.y),
                        static_cast<uint8_t>(Encoded.z)};
    }
    visible[0] += pick[i] == Coral;
    visible[1] += pick[i] == Cyan;
    visible[2] += pick[i] == Gold;
    if (g.id != pick[i] || depth[i] != gDepth[i] ||
        forward[i].r != deferred[i].r || forward[i].g != deferred[i].g ||
        forward[i].b != deferred[i].b)
    {
      ++mismatched;
    }
  }
  // 画面座標(336,140)のクリックに相当する。IDを読み、外周2画素を着色。
  constexpr int PickX = 336, PickY = 140;
  const uint32_t Selected = pick[PickY * Width + PickX];
  selection = deferred;
  for (int y = 2; y < Height - 2; ++y)
  {
    for (int x = 2; x < Width - 2; ++x)
    {
      const int I = y * Width + x;
      if (Selected && pick[I] != Selected &&
          (pick[I - 1] == Selected || pick[I + 1] == Selected ||
           pick[I - Width] == Selected || pick[I + Width] == Selected ||
           pick[I - 2] == Selected || pick[I + 2] == Selected ||
           pick[I - 2 * Width] == Selected || pick[I + 2 * Width] == Selected))
      {
        selection[I] = {255, 255, 233};
      }
    }
  }
  std::printf("Selected: 0x%08x\n", static_cast<unsigned>(Selected));
  std::printf("Forward / Deferred / ID mismatches: %zu; objects: %zu/%zu/%zu\n",
              mismatched, visible[0], visible[1], visible[2]);
  return mismatched == 0 && Selected == Cyan && visible[0] && visible[1] &&
                 visible[2] && Save("forward.bmp", forward) &&
                 Save("deferred.bmp", deferred) &&
                 Save("normal.bmp", normalDebug) && Save("ids.bmp", idDebug) &&
                 Save("depth.bmp", depthDebug) &&
                 Save("selection.bmp", selection)
             ? EXIT_SUCCESS
             : EXIT_FAILURE;
}
