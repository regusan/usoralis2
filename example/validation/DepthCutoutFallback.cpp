/// @file DepthCutout.cpp
/// @brief 切り抜きの可視判定を先行させる二段描画例。
#include <usoralis/Renderer.hpp>
#include "BmpWriter.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <vector>

namespace
{
using namespace usoralis;
using namespace usoralis::example;
constexpr int Width = 400;
constexpr int Height = 260;
constexpr std::size_t Count = Width * Height;
constexpr uint16_t FarDepth = 0xffff;
constexpr Rgb8 Background{23, 32, 49};
constexpr std::array IdColors{Rgb8{40, 128, 220}, Rgb8{81, 201, 135},
                              Rgb8{236, 124, 67}};

/// @brief 各カードの描画領域と深度。
struct Layer
{
  float x0, y0, x1, y1, depth;
};

/// @brief カードの色と位置はアプリが選ぶ。
constexpr std::array Layers{
    Layer{-.92f, -.8f, .92f, .8f, .62f},
    Layer{-.48f, -.67f, .80f, .71f, .1f},
    Layer{-.80f, -.57f, .52f, .57f, -.42f},
};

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
};

/// @brief 既にクリップ空間にある頂点を渡す。
Vertex Project(const Vertex& vertex, const Uniform&)
{
  return vertex;
}

/// @brief 描画範囲とUVだけを受け取る一時画素。
struct Candidate
{
  Vec2 uv{};
  bool covered = false;
};

/// @brief 現行APIにはdiscardがないので、一時画素へ可視判定の材料を渡す。
Candidate Stage(const FragmentInput& in, const Uniform&)
{
  return {in.uv, true};
}

/// @brief 格子の円孔と斜め方向のスリットを生成する。
bool IsSolid(Vec2 uv, std::size_t layer)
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
Rgb8 Shade(Vec2 uv, std::size_t layer)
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
bool RenderLayer(std::size_t layer, BufferView<Pixel> target, Submit submit)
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
  const Uniform Params{layer};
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

/// @brief 比較用の2画像が全画素で一致するか調べる。
bool Same(const std::vector<Rgb8>& a, const std::vector<Rgb8>& b)
{
  return std::ranges::equal(a, b,
                            [](Rgb8 a, Rgb8 b)
                            {
                              return a.red == b.red && a.green == b.green &&
                                     a.blue == b.blue;
                            });
}
}  // namespace

/// @brief 前後に重なったカードを描き、先行可視判定と直接描画の一致を検証する。
int main()
{
  static RenderStorage<8192, 16> storage;
  auto context = storage.Context();
  std::vector<Candidate> candidates(Count);
  std::vector<Winner> visible(Count);
  std::vector<Rgb8> reference(Count, Background), resolved(Count, Background),
      mask(Count, Background);
  std::size_t directCalls = 0;
  std::size_t acceptedCalls = 0;

  const BufferView<Candidate> Target{std::span{candidates}, Width, Height,
                                     Width};
  const auto Capture = [&](const Pipeline& pipeline, const MeshBinding& binding,
                           BoundVertexShader vs, BoundPixelShader<Candidate> ps,
                           BufferView<Candidate> target)
  {
    return Draw(context, pipeline, binding, vs, ps, target);
  };

  // 比較用の直接描画は奥から手前へ。可視画素の途中結果も毎回着色する。
  for (std::size_t layer = 0; layer < Layers.size(); ++layer)
  {
    std::ranges::fill(candidates, Candidate{});
    if (!RenderLayer<Stage>(layer, Target, Capture))
    {
      return 1;
    }
    const auto Depth =
        static_cast<uint16_t>((Layers[layer].depth + 1.0f) * 32767.5f);
    for (std::size_t i = 0; i < Count; ++i)
    {
      const auto& hit = candidates[i];
      if (hit.covered && IsSolid(hit.uv, layer))
      {
        reference[i] = Shade(hit.uv, layer);
        ++directCalls;
        if (Depth < visible[i].z)
        {
          visible[i] = {hit.uv, Depth, static_cast<uint8_t>(layer)};
        }
      }
    }
  }

  // アプリの先行可視判定を通過した画素だけに照明・模様を適用する。
  std::array<std::size_t, Layers.size()> layerCounts{};
  for (std::size_t i = 0; i < Count; ++i)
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
  std::cout << "direct shade calls=" << directCalls
            << ", visible shade calls=" << acceptedCalls << '\n'
            << "winner coverage=" << layerCounts[0] << ',' << layerCounts[1]
            << ',' << layerCounts[2] << '\n';
  if (!Same(reference, resolved) || acceptedCalls >= directCalls ||
      std::ranges::any_of(layerCounts,
                          [](std::size_t n)
                          {
                            return n == 0;
                          }))
  {
    std::cerr << "Comparison failed\n";
    return 1;
  }
  return WriteBmp24("depth-cutout-color.bmp", resolved, Width, Height) &&
                 WriteBmp24("depth-cutout-visibility.bmp", mask, Width, Height)
             ? 0
             : 1;
}
