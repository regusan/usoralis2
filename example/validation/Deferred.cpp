#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <samples/deferred/Deferred.hpp>
#include <vector>
#include "BmpWriter.hpp"

namespace
{
using namespace samples::deferred;
constexpr int Width = 512, Height = 320;
constexpr std::size_t Pixels = Width * Height;
constexpr uint16_t Far = 0xffff;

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

int ColorError(Color a, Color b)
{
  return std::max(
      {std::abs(a.r - b.r), std::abs(a.g - b.g), std::abs(a.b - b.b)});
}

/// @brief 軸・両半球・境界を通る法線と、背景の走査線変換を検証する。
bool CheckPacking()
{
  const Vec3 Normals[] = {
      {1, 0, 0},   {-1, 0, 0},      {0, 1, 0},    {0, -1, 0},
      {0, 0, 1},   {0, 0, -1},      {1, 1, 1},    {-1, 1, -1},
      {1, -1, -1}, {0, -.7f, -.7f}, {1, -.5f, 0},
  };
  for (Vec3 n : Normals)
  {
    n = glm::normalize(n);
    const Vec3 Decoded = DecodeNormal(EncodeNormal(n));
    if (glm::dot(n, Decoded) < .9998f)
    {
      return false;
    }
  }
  for (uint32_t id : {0u, Coral, Cyan, Gold})
  {
    if (DecodeId(EncodeId(id)) != id)
    {
      return false;
    }
  }
  const std::array<GPixel, 3> Row{
      GPixel{0xffff, 0}, {EncodeNormal({0, 0, -1}), EncodeId(Cyan)}, {}};
  std::array<Color, 3> result;
  return ResolveRow(Row, result) && ColorError(result[0], Background) == 0 &&
         ColorError(result[1], Background) != 0 &&
         ColorError(result[2], Background) == 0 &&
         !ResolveRow(Row, std::span{result}.first(2));
}
}  // namespace

int main()
{
  if (!CheckPacking())
  {
    std::fputs("G-buffer packing check failed\n", stderr);
    return EXIT_FAILURE;
  }
  const Geometry GeometryData = MakeScene();
  std::array<Stream, 3> streams;
  const Mesh MeshData = GeometryData.View(streams);
  Scene scene;
  if (!scene.Prepare(MeshData))
  {
    return EXIT_FAILURE;
  }
  const Empty Uniform{};

  static std::array<GPixel, Pixels> gBuffer{};
  static std::array<uint32_t, Pixels> pick{};
  static std::array<uint16_t, Pixels> depth{}, gDepth{};
  static std::array<Color, Pixels> forward, deferred, normalDebug, idDebug;
  static std::array<Color, Pixels> depthDebug, selection;
  forward.fill(Background);
  static RenderStorage<8192, 16> storage;
  auto context = storage.Context();
  const auto Pass = [&](auto ps, auto& output, auto& z)
  {
    z.fill(Far);
    return Render(context, MeshData, ps,
                  BufferView{output, Width, Height, Width},
                  DepthBufferView{z, Width, Height, Width});
  };
  gDepth.fill(Far);
  if (!Pass(MakePixelShader<Forward>()(Uniform), forward, depth) ||
      !scene.DrawGeometry(context, {gBuffer, Width, Height, Width},
                          {gDepth, Width, Height, Width}) ||
      !Pass(MakePixelShader<ObjectId>()(Uniform), pick, depth))
  {
    std::fputs("描画に失敗しました\n", stderr);
    return EXIT_FAILURE;
  }

  for (int y = 0; y < Height; ++y)
  {
    const auto Offset = static_cast<std::size_t>(y) * Width;
    if (!ResolveRow(std::span{gBuffer}.subspan(Offset, Width),
                    std::span{deferred}.subspan(Offset, Width)))
    {
      return EXIT_FAILURE;
    }
  }
  std::size_t depthAndIdMismatches = 0;
  std::size_t backgroundMismatches = 0;
  std::size_t backgroundCount = 0;
  std::size_t changedColors = 0;
  std::array<std::size_t, 3> visible{};
  int maxColorError = 0;
  for (std::size_t i = 0; i < Pixels; ++i)
  {
    const auto& g = gBuffer[i];
    const auto Out = ResolveDebug(g, gDepth[i]);
    normalDebug[i] = Out.normal;
    idDebug[i] = Out.id;
    depthDebug[i] = Out.depth;
    visible[0] += pick[i] == Coral;
    visible[1] += pick[i] == Cyan;
    visible[2] += pick[i] == Gold;
    depthAndIdMismatches += DecodeId(g.id) != pick[i] || depth[i] != gDepth[i];
    const int Error = ColorError(forward[i], deferred[i]);
    maxColorError = std::max(maxColorError, Error);
    changedColors += Error != 0;
    if (pick[i] == 0)
    {
      ++backgroundCount;
      backgroundMismatches += Error != 0 || depth[i] != Far || g.id != 0;
    }
  }
  // 画面座標(336,140)のクリックに相当する。IDを読み、外周2画素を着色。
  constexpr int PickX = 336, PickY = 140;
  const uint32_t Selected = pick[PickY * Width + PickX];
  DrawSelection(pick, deferred, selection, Selected, Width, Height);
  std::printf("Selected: 0x%08x\n", static_cast<unsigned>(Selected));
  std::printf(
      "G-buffer: %zu B/px; depth/ID mismatches: %zu; background: %zu/%zu "
      "errors\n",
      sizeof(GPixel), depthAndIdMismatches, backgroundMismatches,
      backgroundCount);
  std::printf(
      "Forward / Deferred max channel error: %d/255; differing pixels: %zu; "
      "objects: %zu/%zu/%zu\n",
      maxColorError, changedColors, visible[0], visible[1], visible[2]);
  // Octahedral量子化で照明色は変わり得る。深度とIDは厳密一致させる。
  constexpr int AllowedColorError = 4;
  return depthAndIdMismatches == 0 && backgroundCount != 0 &&
                 backgroundMismatches == 0 &&
                 maxColorError <= AllowedColorError && Selected == Cyan &&
                 visible[0] && visible[1] && visible[2] &&
                 Save("forward.bmp", forward) &&
                 Save("deferred.bmp", deferred) &&
                 Save("normal.bmp", normalDebug) && Save("ids.bmp", idDebug) &&
                 Save("depth.bmp", depthDebug) &&
                 Save("selection.bmp", selection)
             ? EXIT_SUCCESS
             : EXIT_FAILURE;
}
