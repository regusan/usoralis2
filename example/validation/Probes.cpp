#include <usoralis/Renderer.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <glm/geometric.hpp>
#include <string_view>
#include <vector>

#include "BmpWriter.hpp"

namespace app_probes
{
using namespace usoralis;
constexpr int Width = 384, Height = 256;
constexpr int Pixels = Width * Height;
constexpr Color Background{18, 26, 39};
constexpr Color Warm{244, 138, 77}, NearColor{42, 219, 168};
using Image = std::array<Color, Pixels>;
using Depth = std::array<uint16_t, Pixels>;

struct Empty
{
};
struct VertexData
{
  Vec4 position;
  Vec3 distance;
};
struct VertexResult
{
  Vec4 clipPosition;
  Vec3 distance;
};
struct WireInput
{
  USORALIS_INTERPOLATION(NoPerspective) Vec3 distance;
};

VertexResult Vertex(const VertexData& in, const Empty&)
{
  return {in.position, in.distance};
}

Color Solid(const Empty&, const Color& color)
{
  return color;
}

/// @brief 三角形ごとの辺への距離が幅以内なら線色を返す。
Color Wire(const WireInput& in, const Empty&)
{
  const float D = std::min({in.distance.x, in.distance.y, in.distance.z});
  if (D < 1.6f)
  {
    return {143, 244, 237};
  }
  return {35, 50, 67};
}

struct Canvas
{
  Image pixels;
  Depth depth;
  RenderStorage<4096, 16> scratch;
  RenderContext context = scratch.Context();

  void Clear()
  {
    pixels.fill(Background);
    depth.fill(0xffff);
  }

  bool DrawMesh(const Mesh& mesh, BoundPixelShader<Color> ps)
  {
    const Empty Uniform{};
    const auto Vs = MakeVertexShader<Vertex>()(Uniform);
    Pipeline pipeline;
    MeshBinding binding;
    const DepthBufferView Z{depth, Width, Height, Width};
    return PreparePipeline(pipeline, Vs, ps) == DrawResult::Success &&
           BindMesh(binding, pipeline, mesh) == DrawResult::Success &&
           Draw(context, pipeline, binding, Vs, ps,
                BufferView{pixels, Width, Height, Width},
                &Z) == DrawResult::Success;
  }

  bool Save(const char* path) const
  {
    std::vector<example::Rgb8> out;
    out.reserve(pixels.size());
    for (const auto& p : pixels)
    {
      out.push_back({p.r, p.g, p.b});
    }
    return example::WriteBmp24(path, out, Width, Height).has_value();
  }
};

/// @brief w=1の座標をバッファ全体の画素座標に写す。
Vec2 Screen(Vec4 p)
{
  return {(p.x + 1) * Width * .5f, (1 - p.y) * Height * .5f};
}

/// @brief 三角形頂点から対辺までの画素距離。
float Altitude(Vec2 a, Vec2 b, Vec2 c)
{
  const Vec2 Edge = c - b;
  const Vec2 Offset = a - b;
  return std::abs(Edge.x * Offset.y - Edge.y * Offset.x) / glm::length(Edge);
}

bool Wireframe(Canvas& canvas)
{
  const Vec4 Corners[] = {{-.70f, -.45f, -.30f, 1}, {0, .82f, -.10f, 1},
                          {.70f, -.36f, -.25f, 1},  {-.08f, -.71f, .55f, 1},
                          {.05f, -.10f, -.84f, 1},  {0, .17f, .70f, 1}};
  // 6頂点の八面体。辺距離は三角形ごとに異なるため頂点を展開する。
  const uint16_t Faces[] = {0, 1, 4, 1, 2, 4, 2, 3, 4, 3, 0, 4,
                            0, 1, 5, 1, 2, 5, 2, 3, 5, 3, 0, 5};
  Vec4 positions[24];
  Vec3 distances[24];
  uint16_t indices[24];
  for (int face = 0; face < 24; face += 3)
  {
    for (int i = 0; i < 3; ++i)
    {
      const Vec4 A = Corners[Faces[face + i]];
      const Vec4 B = Corners[Faces[face + (i + 1) % 3]];
      const Vec4 C = Corners[Faces[face + (i + 2) % 3]];
      positions[face + i] = A;
      distances[face + i] = Vec3{0};
      distances[face + i][i] = Altitude(Screen(A), Screen(B), Screen(C));
      indices[face + i] = static_cast<uint16_t>(face + i);
    }
  }
  const Stream Streams[] = {SoA("position", positions),
                            SoA("distance", distances)};
  const Empty Uniform{};
  return canvas.DrawMesh({Streams, indices, 24},
                         MakePixelShader<Wire>()(Uniform)) &&
         canvas.Save("wireframe.bmp");
}

bool Rectangle(Canvas& canvas, float x0, float y0, float x1, float y1, float z,
               Color color)
{
  const Vec4 Positions[] = {
      {x0, y0, z, 1}, {x1, y0, z, 1}, {x1, y1, z, 1}, {x0, y1, z, 1}};
  const Vec3 Distances[4]{};
  const uint16_t Indices[] = {0, 1, 2, 0, 2, 3};
  const Stream Streams[] = {SoA("position", Positions),
                            SoA("distance", Distances)};
  return canvas.DrawMesh({Streams, Indices, 4},
                         MakePixelShader<Solid>()(color));
}

/// @brief 一段未満で同じ量子化値になる場合と、二段離した場合を比較する。
bool Precision(Canvas& canvas)
{
  constexpr float Step = 2.0f / 65535;
  constexpr float Far = Step * 40000 - 1;
  const auto Pair = [&](float x0, float y0, float delta, bool reverse)
  {
    const auto DrawFar = [&]
    {
      return Rectangle(canvas, x0, y0, x0 + .70f, y0 + .62f, Far, Warm);
    };
    const auto DrawNear = [&]
    {
      return Rectangle(canvas, x0 + .14f, y0 + .11f, x0 + .84f, y0 + .73f,
                       Far - delta, NearColor);
    };
    return reverse ? DrawNear() && DrawFar() : DrawFar() && DrawNear();
  };
  if (!Pair(-.92f, .13f, .25f * Step, false) ||
      !Pair(.07f, .13f, 2 * Step, false) ||
      !Pair(-.92f, -.87f, .25f * Step, true) ||
      !Pair(.07f, -.87f, 2 * Step, true))
  {
    return false;
  }

  constexpr std::size_t RowTop = 77 * Width, RowBottom = 204 * Width;
  const Color Samples[] = {
      canvas.pixels[RowTop + 90], canvas.pixels[RowTop + 280],
      canvas.pixels[RowBottom + 90], canvas.pixels[RowBottom + 280]};
  const uint16_t Values[] = {
      canvas.depth[RowTop + 90], canvas.depth[RowTop + 280],
      canvas.depth[RowBottom + 90], canvas.depth[RowBottom + 280]};
  std::printf("Overlap depths: %u, %u, %u, %u\n", Values[0], Values[1],
              Values[2], Values[3]);
  return Samples[0].r == Warm.r && Samples[1].r == NearColor.r &&
         Samples[2].r == NearColor.r && Samples[3].r == NearColor.r &&
         Values[0] == 40000 && Values[1] == 39998 && Values[2] == 40000 &&
         Values[3] == 39998 && canvas.Save("d16_precision.bmp");
}
}  // namespace app_probes

int main(int argc, char** argv)
{
  static app_probes::Canvas canvas;
  canvas.Clear();
  const std::string_view Mode = argc == 2 ? argv[1] : "";
  if (Mode == "wire")
  {
    return app_probes::Wireframe(canvas) ? EXIT_SUCCESS : EXIT_FAILURE;
  }
  if (Mode == "d16")
  {
    return app_probes::Precision(canvas) ? EXIT_SUCCESS : EXIT_FAILURE;
  }
  std::fputs("Usage: app_probes_demo wire|d16\n", stderr);
  return EXIT_FAILURE;
}
