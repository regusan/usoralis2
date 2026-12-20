#include "../samples/composition/Composition.hpp"
#include "BmpWriter.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <vector>

namespace
{
using namespace samples::composition;
constexpr int Width = 384, Height = 256;
constexpr auto Pixels = Width * Height;
constexpr Color Background{17, 24, 37};
using Image = std::array<Color, Pixels>;
using Depth = std::array<uint16_t, Pixels>;

template <class Pixel>
BufferView<Pixel> View(std::array<Pixel, Pixels>& data)
{
  return {data, Width, Height, Width};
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

bool Decal(RenderContext& context)
{
  static Image target;
  static Depth depth;
  target.fill(Background);
  depth.fill(0xffff);
  if (!RenderDecalReceivers(context, View(target), View(depth)) ||
      !Save("decal_before.bmp", target))
  {
    return false;
  }
  const int Projected = ProjectDecal(View(target), View(depth));
  std::printf("Projected decal pixels: %d\n", Projected);
  return Projected > 0 && Save("decal.bmp", target);
}

bool Transparency(RenderContext& context)
{
  static Image base, unsorted, sorted;
  static Depth opaqueDepth, fragmentDepth;
  static Image fragmentColor;
  base.fill(Background);
  opaqueDepth.fill(0xffff);
  const Color Obstacle{220, 230, 246};
  if (!DrawPanel(context, Panel(-.10f, -.82f, .08f, .78f, -.61f, -.61f),
                 Obstacle, View(base), View(opaqueDepth)))
  {
    return false;
  }

  std::array<Layer, 3> layers{
      Layer{
          Panel(-.50f, -.69f, .80f, .33f, -.30f, -.30f), {249, 190, 71}, -.30f},
      Layer{Panel(-.90f, -.32f, .41f, .66f, .45f, .45f), {244, 88, 148}, .45f},
      Layer{Panel(-.73f, -.54f, .61f, .52f, .06f, .06f), {74, 207, 236}, .06f},
  };
  if (!BlendLayers(context, layers, View(base), View(opaqueDepth),
                   View(unsorted), View(fragmentColor), View(fragmentDepth)))
  {
    return false;
  }
  std::ranges::sort(layers, std::greater{}, &Layer::z);
  if (!BlendLayers(context, layers, View(base), View(opaqueDepth), View(sorted),
                   View(fragmentColor), View(fragmentDepth)))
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
}  // namespace

int main()
{
  static usoralis::RenderStorage<2048, 16> scratch;
  auto context = scratch.Context();
  return Decal(context) && Transparency(context) ? EXIT_SUCCESS : EXIT_FAILURE;
}
