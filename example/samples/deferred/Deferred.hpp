#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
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

/// @brief Octahedral法線16ビットとサンプル内ID16ビットを持つ1画素。
struct GPixel
{
  uint16_t normal = 0;
  uint16_t id = 0;  ///< 0は未描画の背景。
};
static_assert(sizeof(GPixel) == 4);

/// @brief 公開の32ビットIDを、この例の小さな材質表のスロットに写す。
inline constexpr uint16_t EncodeId(uint32_t id)
{
  switch (id)
  {
    case Coral:
      return 1;
    case Cyan:
      return 2;
    case Gold:
      return 3;
    default:
      return 0;
  }
}

/// @brief 画素内のスロットを元のピッキングIDに戻す。
inline constexpr uint32_t DecodeId(uint16_t id)
{
  switch (id)
  {
    case 1:
      return Coral;
    case 2:
      return Cyan;
    case 3:
      return Gold;
    default:
      return 0;
  }
}

/// @brief 単位ベクトルの符号を維持して八面体の下半球を折り返す。
inline Vec2 FoldNormal(Vec2 xy)
{
  return {(1.0f - std::abs(xy.y)) * (xy.x < 0.0f ? -1.0f : 1.0f),
          (1.0f - std::abs(xy.x)) * (xy.y < 0.0f ? -1.0f : 1.0f)};
}

/// @brief 法線をOctahedral投影し、各軸を8ビットに丸める。
inline uint16_t EncodeNormal(Vec3 normal)
{
  const float L1 = std::abs(normal.x) + std::abs(normal.y) + std::abs(normal.z);
  if (L1 == 0.0f)
  {
    return 0x8080;
  }
  Vec2 xy = Vec2{normal.x, normal.y} / L1;
  if (normal.z < 0.0f)
  {
    xy = FoldNormal(xy);
  }
  const auto Quantize = [](float v)
  {
    return static_cast<uint16_t>(std::clamp(v, -1.0f, 1.0f) * 127.0f + 128.5f);
  };
  return static_cast<uint16_t>(Quantize(xy.x) | (Quantize(xy.y) << 8));
}

/// @brief Octahedralの2軸を単位長の3次元法線に戻す。
inline Vec3 DecodeNormal(uint16_t packed)
{
  constexpr float Scale = 1.0f / 127.0f;
  Vec2 xy{(static_cast<int>(packed & 0xff) - 128) * Scale,
          (static_cast<int>(packed >> 8) - 128) * Scale};
  const float Z = 1.0f - std::abs(xy.x) - std::abs(xy.y);
  if (Z < 0.0f)
  {
    xy = FoldNormal(xy);
  }
  return glm::normalize(Vec3{xy, Z});
}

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
/// @brief 復元した法線と元のIDで照明を計算する。
inline Color ShadeNormal(Vec3 normal, uint32_t id)
{
  if (id == 0)
  {
    return Background;
  }
  const Vec3 L = glm::normalize(Vec3{-0.4f, .7f, -1.0f});
  const float Light = .2f + .8f * std::max(0.0f, glm::dot(normal, L));
  const Color Albedo = IdColor(id);
  return {static_cast<uint8_t>(Albedo.r * Light),
          static_cast<uint8_t>(Albedo.g * Light),
          static_cast<uint8_t>(Albedo.b * Light)};
}

/// @brief G-bufferの1画素を照明する。背景では法線の復元を省く。
inline Color Shade(const GPixel& pixel)
{
  if (pixel.id == 0)
  {
    return Background;
  }
  return ShadeNormal(DecodeNormal(pixel.normal), DecodeId(pixel.id));
}

inline GPixel Store(const Surface& in, const Empty&)
{
  return {EncodeNormal(in.normal), EncodeId(in.id)};
}

/// @brief 量子化しない法線で、比較用のForward画像を描く。
inline Color Forward(const Surface& in, const Empty&)
{
  return ShadeNormal(glm::normalize(in.normal), in.id);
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

  /// @brief 形状と呼び出し元のストリーム配列を参照する。
  Mesh View(std::array<Stream, 3>& streams) const;
};

/// @brief この例の3つの多面体を呼び出し元に渡す。
Geometry MakeScene();

/// @brief G-bufferのパイプラインとメッシュを一度だけ準備する。
class Scene
{
 public:
  /// @brief 描画に使うメッシュを束縛する。
  bool Prepare(const Mesh& mesh)
  {
    const auto Vs = MakeVertexShader<Vertex>()(empty_);
    return PreparePipeline(pipeline_, Vs, MakePixelShader<Store>()(empty_)) ==
               DrawResult::Success &&
           BindMesh(binding_, pipeline_, mesh) == DrawResult::Success;
  }

  /// @brief G-bufferとD16へ描画する。クリアや割り当ては行わない。
  bool DrawGeometry(RenderContext& context, BufferView<GPixel> output,
                    const DepthBufferView& depth) const
  {
    return Draw(context, pipeline_, binding_,
                MakeVertexShader<Vertex>()(empty_),
                MakePixelShader<Store>()(empty_), output,
                &depth) == DrawResult::Success;
  }

 private:
  Empty empty_;
  Pipeline pipeline_;
  MeshBinding binding_;
};

/// @brief 1走査線を照明し、呼び出し元が選んだ画素型へ直接変換する。
template <class Pixel, class Convert>
bool ResolveRow(std::span<const GPixel> input, std::span<Pixel> output,
                Convert convert)
{
  if (input.size() != output.size())
  {
    return false;
  }
  std::ranges::transform(input, output.begin(),
                         [&](const GPixel& pixel)
                         {
                           return convert(Shade(pixel));
                         });
  return true;
}

/// @brief 1走査線をRGB888へ変換する。
inline bool ResolveRow(std::span<const GPixel> input, std::span<Color> output)
{
  return ResolveRow(input, output,
                    [](Color pixel)
                    {
                      return pixel;
                    });
}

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

/// @brief 法線・深度・IDの診断画像用の表示色。
struct DebugOutputs
{
  Color id, normal, depth;
};

/// @brief 保存用の診断色を作る。通常の走査線描画には使わない。
inline DebugOutputs ResolveDebug(const GPixel& g, uint16_t z)
{
  DebugOutputs out{IdColor(DecodeId(g.id)), Background, Background};
  if (g.id != 0)
  {
    const auto Level = static_cast<uint8_t>(255 - (z >> 8));
    out.depth = {Level, Level, Level};
    const Vec3 Encoded = (DecodeNormal(g.normal) * .5f + .5f) * 255.0f;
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
