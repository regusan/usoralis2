#pragma once

#include <algorithm>
#include <glm/geometric.hpp>
#include <span>
#include <usoralis/Renderer.hpp>

namespace samples::deferred
{
using namespace usoralis;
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

inline VertexOut Vertex(const Input& in, const Empty&)
{
  return {{in.position, 1}, in.normal, in.id};
}
inline Color IdColor(uint32_t id)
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
inline Color Shade(const GPixel& pixel)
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
inline GPixel Store(const Surface& in, const Empty&)
{
  return {glm::normalize(in.normal), in.id};
}
inline Color Forward(const Surface& in, const Empty& uniform)
{
  return Shade(Store(in, uniform));
}
inline uint32_t ObjectId(const Surface& in, const Empty&)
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
  void Gem(Vec2 center, Vec2 scale, float front, uint32_t id);
};

template <class Pixel>
bool Render(RenderContext& context, const Mesh& mesh,
            BoundPixelShader<Pixel> ps, BufferView<Pixel> output,
            const DepthBufferView& depth)
{
  const Empty Uniform{};
  const auto Vs = MakeVertexShader<Vertex>()(Uniform);
  Pipeline pipeline;
  MeshBinding binding;
  return PreparePipeline(pipeline, Vs, ps) == DrawResult::Success &&
         BindMesh(binding, pipeline, mesh) == DrawResult::Success &&
         Draw(context, pipeline, binding, Vs, ps, output, &depth) ==
             DrawResult::Success;
}

/// @brief G-bufferの1画素を照明・法線・深度・IDの表示色に変換する。
struct Outputs
{
  Color lit, id, normal, depth;
};

inline Outputs Resolve(const GPixel& g, uint32_t id, uint16_t z)
{
  Outputs out;
  out.lit = Shade(g);
  out.id = IdColor(id);
  out.normal = Background;
  out.depth = Background;
  if (g.id != 0)
  {
    const auto Level = static_cast<uint8_t>(255 - (z >> 8));
    out.depth = {Level, Level, Level};
    const Vec3 Encoded = (g.normal * .5f + .5f) * 255.0f;
    out.normal = {static_cast<uint8_t>(Encoded.x),
                  static_cast<uint8_t>(Encoded.y),
                  static_cast<uint8_t>(Encoded.z)};
  }
  return out;
}

/// @brief
/// 選択IDの外周を描く。入力・出力画像とピッキング結果はいずれも呼び出し元所有。
inline void DrawSelection(std::span<const uint32_t> pick,
                          std::span<const Color> deferred,
                          std::span<Color> selection, uint32_t selected,
                          int width, int height)
{
  std::ranges::copy(deferred, selection.begin());
  for (int y = 2; y < height - 2; ++y)
  {
    for (int x = 2; x < width - 2; ++x)
    {
      const int I = y * width + x;
      if (selected && pick[I] != selected &&
          (pick[I - 1] == selected || pick[I + 1] == selected ||
           pick[I - width] == selected || pick[I + width] == selected ||
           pick[I - 2] == selected || pick[I + 2] == selected ||
           pick[I - 2 * width] == selected || pick[I + 2 * width] == selected))
      {
        selection[I] = {255, 255, 233};
      }
    }
  }
}
}  // namespace samples::deferred
