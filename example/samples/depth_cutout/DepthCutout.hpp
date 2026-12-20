#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <samples/Rgb8.hpp>
#include <usoralis/Renderer.hpp>

namespace samples::depth_cutout
{
using namespace usoralis;
using usoralis::example::Rgb8;
constexpr uint16_t FarDepth = 0xffff;
constexpr Rgb8 Background{23, 32, 49};
extern const std::array<Rgb8, 3> IdColors;

/// @brief 各カードの描画領域と深度。
struct Layer
{
  float x0, y0, x1, y1, depth;
};

/// @brief カードの色と位置はアプリが選ぶ。
extern const std::array<Layer, 3> Layers;

/// @brief 頂点入力と画素側への出力。
struct Vertex
{
  Vec4 clipPosition;
  Vec2 uv;
};

/// @brief UVを画面上で補間する。
struct FragmentInput
{
  USORALIS_INTERPOLATION(NoPerspective) Vec2 uv;
};

/// @brief 使用するシェーダーの対象カード。
struct Uniform
{
  std::size_t layer;
  std::size_t* shadeCalls = nullptr;
};

/// @brief 既にクリップ空間にある頂点を渡す。
inline Vertex Project(const Vertex& vertex, const Uniform&)
{
  return vertex;
}

/// @brief 描画範囲とUVだけを受け取る一時画素。
struct Candidate
{
  Vec2 uv{};
  bool covered = false;
};

/// @brief アプリによる切り抜きと比較するため、UVと被覆を一時画素へ渡す。
inline Candidate Stage(const FragmentInput& in, const Uniform&)
{
  return {in.uv, true};
}

/// @brief 格子の円孔と斜め方向のスリットを生成する。
inline bool IsSolid(Vec2 uv, std::size_t layer)
{
  if (layer == 0)
  {
    return true;
  }
  if (layer == 1)
  {
    const float Coord = 10.0f * uv.x + 4.0f * uv.y;
    return Coord - std::floor(Coord) > 0.27f;
  }
  const float U = uv.x * 7.0f;
  const float V = uv.y * 5.0f;
  const float X = U - std::floor(U) - .5f;
  const float Y = V - std::floor(V) - .5f;
  return X * X + Y * Y > .126f;
}

/// @brief 各不透明画素をカード固有の模様で着色する。
inline Rgb8 Shade(Vec2 uv, std::size_t layer)
{
  const float Phase = uv.x * 54.0f + 2.5f * std::sin(uv.y * 37.0f);
  const float Texture = .78f + .22f * std::sin(Phase) * std::sin(39.0f * uv.y);
  constexpr std::array Palette{Rgb8{46, 158, 209}, Rgb8{86, 214, 156},
                               Rgb8{251, 164, 72}};
  const Rgb8 Base = Palette[layer];
  return {static_cast<uint8_t>(Texture * static_cast<float>(Base.red)),
          static_cast<uint8_t>(Texture * static_cast<float>(Base.green)),
          static_cast<uint8_t>(Texture * static_cast<float>(Base.blue))};
}

/// @brief 同じカード形状を任意の画素シェーダーで描く。
template <auto PsMain, class Pixel, class Submit>
bool RenderLayer(std::size_t layer, BufferView<Pixel> target, Submit submit,
                 std::size_t* shadeCalls = nullptr)
{
  const auto& rect = Layers[layer];
  const Vec4 Positions[] = {{rect.x0, rect.y0, rect.depth, 1},
                            {rect.x1, rect.y0, rect.depth, 1},
                            {rect.x1, rect.y1, rect.depth, 1},
                            {rect.x0, rect.y1, rect.depth, 1}};
  const Vec2 Uvs[] = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};
  const uint16_t Indices[] = {0, 1, 2, 0, 2, 3};
  const Stream Streams[] = {SoA("clipPosition", Positions), SoA("uv", Uvs)};
  const Mesh MeshData{Streams, Indices, 4};
  const Uniform Params{layer, shadeCalls};
  const auto Vs = MakeVertexShader<Project>()(Params);
  const auto Ps = MakePixelShader<PsMain>()(Params);
  Pipeline pipeline;
  MeshBinding binding;
  return PreparePipeline(pipeline, Vs, Ps) == DrawResult::Success &&
         BindMesh(binding, pipeline, MeshData) == DrawResult::Success &&
         submit(pipeline, binding, Vs, Ps, target) == DrawResult::Success;
}

/// @brief 可視パスで最後に残ったカードと描画位置を保持する。
struct Winner
{
  Vec2 uv{};
  uint16_t z = FarDepth;
  uint8_t layer = 255;
};

/// @brief 切り抜きが通ったときだけ可視カードを記録する。
inline std::optional<Rgb8> Mark(const FragmentInput& in, const Uniform& params)
{
  if (!IsSolid(in.uv, params.layer))
  {
    return std::nullopt;
  }
  return IdColors[params.layer];
}

/// @brief 深度テストを通過した画素だけ着色する。
inline std::optional<Rgb8> ShadeVisible(const FragmentInput& in,
                                        const Uniform& params)
{
  if (!IsSolid(in.uv, params.layer))
  {
    return std::nullopt;
  }
  ++*params.shadeCalls;
  return Shade(in.uv, params.layer);
}

/// @brief 切り抜き付き深度プリパス。通過した画素に可視マスクを書く。
template <auto Ps = Mark, class Pixel>
inline bool Prepass(RenderContext& context, BufferView<Pixel> mask,
                    const DepthBufferView& depth)
{
  const auto submit = [&](const Pipeline& pipeline, const MeshBinding& binding,
                          BoundVertexShader vs, BoundPixelShader<Pixel> ps,
                          BufferView<Pixel> target)
  {
    return Draw(context, pipeline, binding, vs, ps, target, &depth,
                std::nullopt, DepthState{DepthCompare::Less, true});
  };
  for (std::size_t layer = Layers.size(); layer > 0; --layer)
  {
    if (!RenderLayer<Ps>(layer - 1, mask, submit))
    {
      return false;
    }
  }
  return true;
}

/// @brief プリパスと等しい深度に限って描画し、深度は更新しない。
template <auto Ps = ShadeVisible, class Pixel>
inline bool ColorPass(RenderContext& context, BufferView<Pixel> color,
                      const DepthBufferView& depth, std::size_t& shadeCalls)
{
  const auto submit = [&](const Pipeline& pipeline, const MeshBinding& binding,
                          BoundVertexShader vs, BoundPixelShader<Pixel> ps,
                          BufferView<Pixel> target)
  {
    return Draw(context, pipeline, binding, vs, ps, target, &depth,
                std::nullopt, DepthState{DepthCompare::Equal, false});
  };
  for (std::size_t layer = 0; layer < Layers.size(); ++layer)
  {
    if (!RenderLayer<Ps>(layer, color, submit, &shadeCalls))
    {
      return false;
    }
  }
  return true;
}
/// @brief アプリ側で直接描画と可視判定を行い、色・マスク・比較回数を返す。
inline bool RenderFallback(RenderContext& context, BufferView<Candidate> target,
                           std::span<Winner> visible, std::span<Rgb8> reference,
                           std::span<Rgb8> resolved, std::span<Rgb8> mask,
                           std::size_t& directCalls, std::size_t& acceptedCalls,
                           std::array<std::size_t, 3>& layerCounts)
{
  if (target.width <= 0 || target.height <= 0 ||
      target.stride < static_cast<std::size_t>(target.width))
  {
    return false;
  }
  const auto width = static_cast<std::size_t>(target.width);
  const auto height = static_cast<std::size_t>(target.height);
  if (target.pixels.size() < width ||
      (height - 1) > (target.pixels.size() - width) / target.stride ||
      width > visible.size() / height || width > reference.size() / height ||
      width > mask.size() / height || width > resolved.size() / height)
  {
    return false;
  }
  const auto count = width * height;
  const auto Capture = [&](const Pipeline& pipeline, const MeshBinding& binding,
                           BoundVertexShader vs, BoundPixelShader<Candidate> ps,
                           BufferView<Candidate> target)
  {
    return Draw(context, pipeline, binding, vs, ps, target);
  };

  // 比較用の直接描画は奥から手前へ。可視画素の途中結果も毎回着色する。
  for (std::size_t layer = 0; layer < Layers.size(); ++layer)
  {
    for (std::size_t y = 0; y < height; ++y)
    {
      std::ranges::fill(target.pixels.subspan(y * target.stride, width),
                        Candidate{});
    }
    if (!RenderLayer<Stage>(layer, target, Capture))
    {
      return false;
    }
    const auto Depth =
        static_cast<uint16_t>((Layers[layer].depth + 1.0f) * 32767.5f);
    for (std::size_t y = 0; y < height; ++y)
    {
      const auto row = target.pixels.subspan(y * target.stride, width);
      const auto first = y * width;
      for (std::size_t x = 0; x < width; ++x)
      {
        const auto& hit = row[x];
        if (hit.covered && IsSolid(hit.uv, layer))
        {
          const auto i = first + x;
          reference[i] = Shade(hit.uv, layer);
          ++directCalls;
          if (Depth < visible[i].z)
          {
            visible[i] = {hit.uv, Depth, static_cast<uint8_t>(layer)};
          }
        }
      }
    }
  }

  // アプリの先行可視判定を通過した画素だけに照明・模様を適用する。
  for (std::size_t i = 0; i < count; ++i)
  {
    const auto& hit = visible[i];
    if (hit.z < FarDepth)
    {
      ++acceptedCalls;
      ++layerCounts[hit.layer];
      resolved[i] = Shade(hit.uv, hit.layer);
      mask[i] = IdColors[hit.layer];
    }
  }
  return true;
}
}  // namespace samples::depth_cutout
