#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/geometric.hpp>
#include <usoralis/Renderer.hpp>

namespace samples::composition
{
using namespace usoralis;
using Quad = std::array<Vec4, 4>;

struct Empty
{
};
struct PositionIn
{
  Vec4 clip;
};
struct PositionOut
{
  Vec4 clipPosition;
};
inline PositionOut Vertex(const PositionIn& in, const Empty&)
{
  return {in.clip};
}
inline Color Solid(const Empty&, const Color& color)
{
  return color;
}

/// @brief 比較に使う入力を単純にするため、正投影のクリップ座標で四角形を作る。
inline Quad Panel(float x0, float y0, float x1, float y1, float z0, float z1)
{
  return {{{x0, y0, z0, 1}, {x1, y0, z1, 1}, {x1, y1, z1, 1}, {x0, y1, z0, 1}}};
}

/// @brief 四角形を公開APIだけで描画する。
inline bool DrawPanel(RenderContext& context, const Quad& quad, Color color,
                      BufferView<Color> target, DepthBufferView depth)
{
  const Vec4 Clips[] = {quad[0], quad[1], quad[2], quad[3]};
  const uint16_t Indices[] = {0, 1, 2, 0, 2, 3};
  const Stream Streams[] = {SoA("clip", Clips)};
  const Mesh Geometry{Streams, Indices, 4};
  const Empty Uniform{};
  const auto Vs = MakeVertexShader<Vertex>()(Uniform);
  const auto Ps = MakePixelShader<Solid>()(color);
  Pipeline pipeline;
  MeshBinding binding;
  return PreparePipeline(pipeline, Vs, Ps) == DrawResult::Success &&
         BindMesh(binding, pipeline, Geometry) == DrawResult::Success &&
         Draw(context, pipeline, binding, Vs, Ps, target, &depth) ==
             DrawResult::Success;
}

inline Color Mix(Color a, Color b, float alpha)
{
  const auto MixChannel = [alpha](uint8_t dst, uint8_t src)
  {
    return static_cast<uint8_t>(std::lround(dst + (src - dst) * alpha));
  };
  return {MixChannel(a.r, b.r), MixChannel(a.g, b.g), MixChannel(a.b, b.b)};
}

/// @brief 不透明面を描き、後段で位置の復元に使うD16を残す。
inline bool RenderDecalReceivers(RenderContext& context,
                                 BufferView<Color> target,
                                 DepthBufferView depth)
{
  return DrawPanel(context, Panel(-.94f, -.68f, -.10f, .64f, .38f, .02f),
                   {54, 92, 133}, target, depth) &&
         DrawPanel(context, Panel(-.10f, -.68f, .94f, .64f, .02f, .58f),
                   {65, 117, 158}, target, depth) &&
         DrawPanel(context, Panel(.09f, -.78f, .33f, .31f, -.65f, -.65f),
                   {254, 183, 87}, target, depth);
}

/// @brief 同寸法の色・深度ビューに投影デカールを合成する。戻り値は変更画素数。
inline int ProjectDecal(BufferView<Color> target, DepthBufferView depth)
{
  int projected = 0;
  for (int y = 0; y < target.height; ++y)
  {
    for (int x = 0; x < target.width; ++x)
    {
      const auto I = y * target.stride + x;
      const auto Z = depth.pixels[y * depth.stride + x];
      if (Z == 0xffff)
      {
        continue;
      }
      // 正投影の逆変換。このデモではクリップ、NDC、ワールド座標が同じ。
      const Vec3 World{2.0f * (x + .5f) / target.width - 1,
                       1 - 2.0f * (y + .5f) / target.height,
                       2.0f * Z / 65535 - 1};
      // 斜めに投影するローカル座標。前の柱を投影体積から除外する。
      const Vec2 Uv{(World.x - .47f * (World.z - .2f)) / .67f,
                    (World.y + .22f * World.z - .05f) / .57f};
      const float R = glm::dot(Uv, Uv);
      const bool Logo = (R > .63f && R < .90f) ||
                        (R < .53f && std::abs(Uv.x + Uv.y * .52f) < .15f);
      if (World.z >= -.05f && World.z <= .65f && Logo)
      {
        target.pixels[I] = Mix(target.pixels[I], {121, 254, 218}, .84f);
        ++projected;
      }
    }
  }
  return projected;
}

struct Layer
{
  Quad quad;
  Color color;
  float z;
};

/// @brief 透明面を指定順に合成する。各ビューは同じ論理寸法を持つ。
inline bool BlendLayers(RenderContext& context,
                        const std::array<Layer, 3>& layers,
                        BufferView<Color> base, DepthBufferView opaqueDepth,
                        BufferView<Color> output,
                        BufferView<Color> fragmentColor,
                        DepthBufferView fragmentDepth)
{
  for (int y = 0; y < base.height; ++y)
  {
    std::copy_n(base.pixels.begin() + y * base.stride, base.width,
                output.pixels.begin() + y * output.stride);
  }
  for (const Layer& layer : layers)
  {
    for (int y = 0; y < base.height; ++y)
    {
      std::copy_n(opaqueDepth.pixels.begin() + y * opaqueDepth.stride,
                  base.width,
                  fragmentDepth.pixels.begin() + y * fragmentDepth.stride);
    }
    if (!DrawPanel(context, layer.quad, layer.color, fragmentColor,
                   fragmentDepth))
    {
      return false;
    }
    for (int y = 0; y < base.height; ++y)
    {
      for (int x = 0; x < base.width; ++x)
      {
        if (fragmentDepth.pixels[y * fragmentDepth.stride + x] <
            opaqueDepth.pixels[y * opaqueDepth.stride + x])
        {
          auto& pixel = output.pixels[y * output.stride + x];
          pixel = Mix(pixel, fragmentColor.pixels[y * fragmentColor.stride + x],
                      .56f);
        }
      }
    }
  }
  return true;
}
}  // namespace samples::composition
