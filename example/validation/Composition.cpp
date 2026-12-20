#include <usoralis/Renderer.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <glm/geometric.hpp>
#include <vector>

#include "BmpWriter.hpp"

namespace app_composition
{
using namespace usoralis;

constexpr int Width = 384, Height = 256;
constexpr auto Pixels = Width * Height;
constexpr Color Background{17, 24, 37};
using Image = std::array<Color, Pixels>;
using Depth = std::array<uint16_t, Pixels>;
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
PositionOut Vertex(const PositionIn& in, const Empty&)
{
  return {in.clip};
}
Color Solid(const Empty&, const Color& color)
{
  return color;
}

/// @brief 比較に使う入力を単純にするため、正投影のクリップ座標で四角形を作る。
Quad Panel(float x0, float y0, float x1, float y1, float z0, float z1)
{
  return {{{x0, y0, z0, 1}, {x1, y0, z1, 1}, {x1, y1, z1, 1}, {x0, y1, z0, 1}}};
}

/// @brief 四角形を公開APIだけで描画する。
bool DrawPanel(const Quad& quad, Color color, Image& target, Depth& depth)
{
  const Vec4 Clips[] = {quad[0], quad[1], quad[2], quad[3]};
  const uint16_t Indices[] = {0, 1, 2, 0, 2, 3};
  const Stream Streams[] = {SoA("clip", Clips)};
  const Mesh Geometry{Streams, Indices, 4};
  const Empty Uniform{};
  const auto Vs = MakeVertexShader<Vertex>()(Uniform);
  const auto Ps = MakePixelShader<Solid>()(color);
  RenderStorage<2048, 16> scratch;
  auto context = scratch.Context();
  Pipeline pipeline;
  MeshBinding binding;
  const DepthBufferView Z{depth, Width, Height, Width};
  return PreparePipeline(pipeline, Vs, Ps) == DrawResult::Success &&
         BindMesh(binding, pipeline, Geometry) == DrawResult::Success &&
         Draw(context, pipeline, binding, Vs, Ps,
              BufferView{target, Width, Height, Width},
              &Z) == DrawResult::Success;
}

Color Mix(Color a, Color b, float alpha)
{
  const auto MixChannel = [alpha](uint8_t dst, uint8_t src)
  {
    return static_cast<uint8_t>(std::lround(dst + (src - dst) * alpha));
  };
  return {MixChannel(a.r, b.r), MixChannel(a.g, b.g), MixChannel(a.b, b.b)};
}

bool Save(const char* path, const Image& pixels)
{
  std::vector<example::Rgb8> image;
  image.reserve(pixels.size());
  for (const Color P : pixels)
  {
    image.push_back({P.r, P.g, P.b});
  }
  return example::WriteBmp24(path, image, Width, Height).has_value();
}

bool Decal()
{
  static Image target;
  static Depth depth;
  target.fill(Background);
  depth.fill(0xffff);
  if (!DrawPanel(Panel(-.94f, -.68f, -.10f, .64f, .38f, .02f), {54, 92, 133},
                 target, depth) ||
      !DrawPanel(Panel(-.10f, -.68f, .94f, .64f, .02f, .58f), {65, 117, 158},
                 target, depth) ||
      !DrawPanel(Panel(.09f, -.78f, .33f, .31f, -.65f, -.65f), {254, 183, 87},
                 target, depth) ||
      !Save("decal_before.bmp", target))
  {
    return false;
  }

  int projected = 0;
  for (int y = 0; y < Height; ++y)
  {
    for (int x = 0; x < Width; ++x)
    {
      const int I = y * Width + x;
      if (depth[I] == 0xffff)
      {
        continue;
      }
      // 正投影の逆変換。このデモではクリップ、NDC、ワールド座標が同じ。
      const Vec3 World{2.0f * (x + .5f) / Width - 1,
                       1 - 2.0f * (y + .5f) / Height,
                       2.0f * depth[I] / 65535 - 1};
      // 斜めに投影するローカル座標。前の柱を投影体積から除外する。
      const Vec2 Uv{(World.x - .47f * (World.z - .2f)) / .67f,
                    (World.y + .22f * World.z - .05f) / .57f};
      const float R = glm::dot(Uv, Uv);
      const bool Logo = (R > .63f && R < .90f) ||
                        (R < .53f && std::abs(Uv.x + Uv.y * .52f) < .15f);
      if (World.z >= -.05f && World.z <= .65f && Logo)
      {
        target[I] = Mix(target[I], {121, 254, 218}, .84f);
        ++projected;
      }
    }
  }
  std::printf("Projected decal pixels: %d\n", projected);
  return projected > 0 && Save("decal.bmp", target);
}

struct Layer
{
  Quad quad;
  Color color;
  float z;
};

bool BlendLayers(const std::array<Layer, 3>& layers, const Image& base,
                 const Depth& opaqueDepth, Image& output)
{
  static Image fragmentColor;
  static Depth fragmentDepth;
  output = base;
  for (const Layer& layer : layers)
  {
    // 各透明物体は不透明層だけを深度テストし、次の透明物体に深度を渡さない。
    fragmentDepth = opaqueDepth;
    if (!DrawPanel(layer.quad, layer.color, fragmentColor, fragmentDepth))
    {
      return false;
    }
    for (int i = 0; i < Pixels; ++i)
    {
      if (fragmentDepth[i] < opaqueDepth[i])
      {
        output[i] = Mix(output[i], fragmentColor[i], .56f);
      }
    }
  }
  return true;
}

bool Transparency()
{
  static Image base, unsorted, sorted;
  static Depth opaqueDepth;
  base.fill(Background);
  opaqueDepth.fill(0xffff);
  const Color Obstacle{220, 230, 246};
  if (!DrawPanel(Panel(-.10f, -.82f, .08f, .78f, -.61f, -.61f), Obstacle, base,
                 opaqueDepth))
  {
    return false;
  }

  std::array<Layer, 3> layers{
      Layer{
          Panel(-.50f, -.69f, .80f, .33f, -.30f, -.30f), {249, 190, 71}, -.30f},
      Layer{Panel(-.90f, -.32f, .41f, .66f, .45f, .45f), {244, 88, 148}, .45f},
      Layer{Panel(-.73f, -.54f, .61f, .52f, .06f, .06f), {74, 207, 236}, .06f},
  };
  if (!BlendLayers(layers, base, opaqueDepth, unsorted))
  {
    return false;
  }
  std::ranges::sort(layers, std::greater{}, &Layer::z);
  if (!BlendLayers(layers, base, opaqueDepth, sorted))
  {
    return false;
  }
  int changed = 0;
  for (int i = 0; i < Pixels; ++i)
  {
    const Color A = unsorted[i], B = sorted[i];
    changed += A.r != B.r || A.g != B.g || A.b != B.b;
    if (opaqueDepth[i] != 0xffff &&
        (B.r != Obstacle.r || B.g != Obstacle.g || B.b != Obstacle.b))
    {
      return false;
    }
  }
  std::printf("Order-dependent pixels: %d (opaque pillar unchanged)\n",
              changed);
  return changed > 0 && Save("transparency_unsorted.bmp", unsorted) &&
         Save("transparency_sorted.bmp", sorted);
}
}  // namespace app_composition

int main()
{
  return app_composition::Decal() && app_composition::Transparency()
             ? EXIT_SUCCESS
             : EXIT_FAILURE;
}
