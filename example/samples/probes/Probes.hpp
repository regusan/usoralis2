#pragma once
#include <algorithm>
#include <usoralis/Renderer.hpp>

namespace samples::probes
{
using namespace usoralis;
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

inline VertexResult Vertex(const VertexData& in, const Empty&)
{
  return {in.position, in.distance};
}

template <class Pixel>
Pixel Solid(const Empty&, const Color& color)
{
  return Pixel{color};
}

/// @brief 三角形ごとの辺への距離が幅以内なら線色を返す。
template <class Pixel>
Pixel Wire(const WireInput& in, const Empty&)
{
  const float D = std::min({in.distance.x, in.distance.y, in.distance.z});
  if (D < 1.6f)
  {
    return {143, 244, 237};
  }
  return {35, 50, 67};
}

/// @brief 色・深度ともアプリが所有し、クリア済みのビューを渡す。
template <class Pixel>
struct Target
{
  RenderContext& context;
  BufferView<Pixel> color;
  DepthBufferView depth;
};
/// @brief 三角形ごとの辺距離・位置・番号を持つ一台分のジオメトリ。
struct WireGeometry
{
  Vec4 positions[24];
  Vec3 distances[24];
  uint16_t indices[24];
};
/// @brief 指定した画面寸法をもとにワイヤーフレーム用のジオメトリを作る。
WireGeometry MakeWire(int width, int height);

template <class Pixel>
bool DrawMesh(Target<Pixel> target, const Mesh& mesh,
              BoundPixelShader<Pixel> ps)
{
  const Empty Uniform{};
  const auto Vs = MakeVertexShader<Vertex>()(Uniform);
  Pipeline pipeline;
  MeshBinding binding;
  return PreparePipeline(pipeline, Vs, ps) == DrawResult::Success &&
         BindMesh(binding, pipeline, mesh) == DrawResult::Success &&
         Draw(target.context, pipeline, binding, Vs, ps, target.color,
              &target.depth) == DrawResult::Success;
}

/// @brief 準備した八面体を呼び出し側の画素型で描く。
template <class Pixel>
bool Wireframe(Target<Pixel> target, const WireGeometry& geometry)
{
  const Stream Streams[] = {SoA("position", geometry.positions),
                            SoA("distance", geometry.distances)};
  const Empty Uniform{};
  return DrawMesh(target, {Streams, geometry.indices, 24},
                  MakePixelShader<Wire<Pixel>>()(Uniform));
}
template <class Pixel>
bool Rectangle(Target<Pixel> target, float x0, float y0, float x1, float y1,
               float z, Color color)
{
  const Vec4 Positions[] = {
      {x0, y0, z, 1}, {x1, y0, z, 1}, {x1, y1, z, 1}, {x0, y1, z, 1}};
  const Vec3 Distances[4]{};
  const uint16_t Indices[] = {0, 1, 2, 0, 2, 3};
  const Stream Streams[] = {SoA("position", Positions),
                            SoA("distance", Distances)};
  return DrawMesh(target, {Streams, Indices, 4},
                  MakePixelShader<Solid<Pixel>>()(color));
}

/// @brief 一段未満で同じ量子化値になる場合と、二段離した場合を比較する。
template <class Pixel>
bool Precision(Target<Pixel> target)
{
  constexpr Color Warm{244, 138, 77}, NearColor{42, 219, 168};
  constexpr float Step = 2.0f / 65535;
  constexpr float Far = Step * 40000 - 1;
  const auto Pair = [&](float x0, float y0, float delta, bool reverse)
  {
    const auto DrawFar = [&]
    {
      return Rectangle(target, x0, y0, x0 + .70f, y0 + .62f, Far, Warm);
    };
    const auto DrawNear = [&]
    {
      return Rectangle(target, x0 + .14f, y0 + .11f, x0 + .84f, y0 + .73f,
                       Far - delta, NearColor);
    };
    return reverse ? DrawNear() && DrawFar() : DrawFar() && DrawNear();
  };
  return Pair(-.92f, .13f, .25f * Step, false) &&
         Pair(.07f, .13f, 2 * Step, false) &&
         Pair(-.92f, -.87f, .25f * Step, true) &&
         Pair(.07f, -.87f, 2 * Step, true);
}
}  // namespace samples::probes
