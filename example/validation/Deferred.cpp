#include <array>
#include <cstdio>
#include <cstdlib>
#include <samples/deferred/Deferred.hpp>
#include <vector>
#include "BmpWriter.hpp"

namespace
{
using namespace usoralis;
constexpr int Width = 512, Height = 320;
constexpr std::size_t Pixels = Width * Height;
bool Save(const char* path, const std::array<Color, Pixels>& pixels)
{
  std::vector<example::Rgb8> image;
  image.reserve(pixels.size());
  for (const auto& pixel : pixels)
  {
    image.push_back({pixel.r, pixel.g, pixel.b});
  }
  return example::WriteBmp24(path, image, Width, Height).has_value();
}
}  // namespace

int main()
{
  using namespace samples::deferred;
  Geometry geometry;
  // 奥→手前→その中間の順で描き、描画順ではなく深度でIDが決まる。
  geometry.Gem({-.37f, .15f}, {.44f, .65f}, .38f, Coral);
  geometry.Gem({.32f, .12f}, {.49f, .57f}, -.26f, Cyan);
  geometry.Gem({-.03f, -.31f}, {.34f, .44f}, .06f, Gold);
  const Stream Streams[] = {SoA("position", geometry.positions),
                            SoA("normal", geometry.normals),
                            SoA("id", geometry.ids)};
  const Mesh Scene{Streams, std::span{geometry.indices}.first(geometry.used),
                   static_cast<std::size_t>(geometry.used)};
  const Empty Uniform{};

  static std::array<GPixel, Pixels> gBuffer{};
  static std::array<uint32_t, Pixels> pick{};
  static std::array<uint16_t, Pixels> depth{}, gDepth{};
  static std::array<Color, Pixels> forward, deferred, normalDebug, idDebug;
  static std::array<Color, Pixels> depthDebug, selection;
  forward.fill(Background);
  static RenderStorage<8192, 16> storage;
  auto context = storage.Context();
  const auto pass = [&](auto ps, auto& output, auto& z)
  {
    z.fill(0xffff);
    return Render(context, Scene, ps, BufferView{output, Width, Height, Width},
                  DepthBufferView{z, Width, Height, Width});
  };
  if (!pass(MakePixelShader<Forward>()(Uniform), forward, depth) ||
      !pass(MakePixelShader<Store>()(Uniform), gBuffer, gDepth) ||
      !pass(MakePixelShader<ObjectId>()(Uniform), pick, depth))
  {
    std::fputs("描画に失敗しました\n", stderr);
    return EXIT_FAILURE;
  }

  std::size_t mismatched = 0;
  std::array<std::size_t, 3> visible{};
  for (std::size_t i = 0; i < Pixels; ++i)
  {
    const auto& g = gBuffer[i];
    const auto out = Resolve(g, pick[i], gDepth[i]);
    deferred[i] = out.lit;
    normalDebug[i] = out.normal;
    idDebug[i] = out.id;
    depthDebug[i] = out.depth;
    visible[0] += pick[i] == Coral;
    visible[1] += pick[i] == Cyan;
    visible[2] += pick[i] == Gold;
    if (g.id != pick[i] || depth[i] != gDepth[i] ||
        forward[i].r != deferred[i].r || forward[i].g != deferred[i].g ||
        forward[i].b != deferred[i].b)
    {
      ++mismatched;
    }
  }
  // 画面座標(336,140)のクリックに相当する。IDを読み、外周2画素を着色。
  constexpr int PickX = 336, PickY = 140;
  const uint32_t Selected = pick[PickY * Width + PickX];
  DrawSelection(pick, deferred, selection, Selected, Width, Height);
  std::printf("Selected: 0x%08x\n", static_cast<unsigned>(Selected));
  std::printf("Forward / Deferred / ID mismatches: %zu; objects: %zu/%zu/%zu\n",
              mismatched, visible[0], visible[1], visible[2]);
  return mismatched == 0 && Selected == Cyan && visible[0] && visible[1] &&
                 visible[2] && Save("forward.bmp", forward) &&
                 Save("deferred.bmp", deferred) &&
                 Save("normal.bmp", normalDebug) && Save("ids.bmp", idDebug) &&
                 Save("depth.bmp", depthDebug) &&
                 Save("selection.bmp", selection)
             ? EXIT_SUCCESS
             : EXIT_FAILURE;
}
