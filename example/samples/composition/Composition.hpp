#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/geometric.hpp>
#include <optional>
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
template <class Pixel>
inline Pixel Solid(const Empty&, const Pixel& color)
{
  return color;
}

/// @brief 比較に使う入力を単純にするため、正投影のクリップ座標で四角形を作る。
inline Quad Panel(float x0, float y0, float x1, float y1, float z0, float z1)
{
  return {{{x0, y0, z0, 1}, {x1, y0, z1, 1}, {x1, y1, z1, 1}, {x0, y1, z0, 1}}};
}

/// @brief 四角形を公開APIだけで描画する。
template <class Pixel>
inline bool DrawPanelPixel(RenderContext& context, const Quad& quad,
                           Pixel color, BufferView<Pixel> target,
                           DepthBufferView depth,
                           std::optional<Viewport> viewport = std::nullopt,
                           DepthState depthState = {})
{
  const Vec4 Clips[] = {quad[0], quad[1], quad[2], quad[3]};
  const uint16_t Indices[] = {0, 1, 2, 0, 2, 3};
  const Stream Streams[] = {SoA("clip", Clips)};
  const Mesh Geometry{Streams, Indices, 4};
  const Empty Uniform{};
  const auto Vs = MakeVertexShader<Vertex>()(Uniform);
  const auto Ps = MakePixelShader<Solid<Pixel>>()(color);
  Pipeline pipeline;
  MeshBinding binding;
  return PreparePipeline(pipeline, Vs, Ps) == DrawResult::Success &&
         BindMesh(binding, pipeline, Geometry) == DrawResult::Success &&
         Draw(context, pipeline, binding, Vs, Ps, target, &depth, viewport,
              depthState) == DrawResult::Success;
}

/// @brief 素材色をアプリで対象の画素型へ変換して描く。
template <class Pixel>
inline bool DrawPanel(RenderContext& context, const Quad& quad, Color color,
                      BufferView<Pixel> target, DepthBufferView depth)
{
  return DrawPanelPixel(context, quad, Pixel(color), target, depth);
}

inline Color Mix(Color a, Color b, float alpha)
{
  const auto MixChannel = [alpha](uint8_t dst, uint8_t src)
  {
    return static_cast<uint8_t>(std::lround(dst + (src - dst) * alpha));
  };
  return {MixChannel(a.r, b.r), MixChannel(a.g, b.g), MixChannel(a.b, b.b)};
}

/// @brief RGB565を必要な画素だけRGB888に展開し、合成して戻す。
inline Rgb565 BlendPixel(Rgb565 dst, Color src, float alpha)
{
  const Color Dst{static_cast<uint8_t>(((dst.value >> 11) & 31u) * 255u / 31u),
                  static_cast<uint8_t>(((dst.value >> 5) & 63u) * 255u / 63u),
                  static_cast<uint8_t>((dst.value & 31u) * 255u / 31u)};
  return Rgb565{Mix(Dst, src, alpha)};
}

inline Color BlendPixel(Color dst, Color src, float alpha)
{
  return Mix(dst, src, alpha);
}

/// @brief 不透明面を描き、後段で位置の復元に使うD16を残す。
template <class Pixel>
inline bool RenderDecalReceivers(RenderContext& context,
                                 BufferView<Pixel> target,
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
template <class Pixel>
inline int ProjectDecal(BufferView<Pixel> target, DepthBufferView depth)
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
        target.pixels[I] = BlendPixel(target.pixels[I], {121, 254, 218}, .84f);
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

/// @brief 奥から手前の透明面を帯ごとに合成し、不透明深度は保持する。
inline bool BlendLayersInBands(RenderContext& context,
                               std::span<const Layer> layers,
                               BufferView<Rgb565> canvas,
                               DepthBufferView opaqueDepth,
                               BufferView<uint8_t> coverage)
{
  if (coverage.width != canvas.width || coverage.height <= 0 ||
      coverage.stride != static_cast<size_t>(coverage.width) ||
      canvas.width != opaqueDepth.width || canvas.height != opaqueDepth.height)
  {
    return false;
  }
  for (int top = 0; top < canvas.height; top += coverage.height)
  {
    const int Rows = std::min(coverage.height, canvas.height - top);
    const BufferView Mask{coverage.pixels, coverage.width, Rows,
                          coverage.stride};
    const DepthBufferView Depth{
        opaqueDepth.pixels.subspan(top * opaqueDepth.stride), canvas.width,
        Rows, opaqueDepth.stride};
    const Viewport Region{0, -top, canvas.width, canvas.height};
    for (const auto& layer : layers)
    {
      std::fill_n(Mask.pixels.begin(), Rows * Mask.stride, uint8_t{0});
      if (!DrawPanelPixel(context, layer.quad, uint8_t{1}, Mask, Depth, Region,
                          {DepthCompare::Less, false}))
      {
        return false;
      }
      for (int y = 0; y < Rows; ++y)
      {
        for (int x = 0; x < canvas.width; ++x)
        {
          if (Mask.pixels[y * Mask.stride + x] != 0)
          {
            auto& pixel = canvas.pixels[(top + y) * canvas.stride + x];
            pixel = BlendPixel(pixel, layer.color, .56f);
          }
        }
      }
    }
  }
  return true;
}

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
