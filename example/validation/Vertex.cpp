#include <samples/triangle/Triangle.hpp>
#include <samples/vertex/Vertex.hpp>
#include "BmpWriter.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <string_view>
#include <vector>

namespace
{
using namespace usoralis;
namespace vertex = samples::vertex;
constexpr int Width = 384, Height = 256;
constexpr Color Background{18, 25, 38};
using Image = std::array<Color, Width * Height>;

/// @brief 画像と描画の作業領域をアプリで持つ。
struct Canvas
{
  Image pixels;
  RenderStorage<8192, 16> workspace;
  RenderContext context = workspace.Context();

  void Clear()
  {
    pixels.fill(Background);
  }

  BufferView<Color> View()
  {
    return {pixels, Width, Height, Width};
  }

  bool Save(const char* path) const
  {
    std::vector<example::Rgb8> rgb;
    rgb.reserve(pixels.size());
    for (const Color& color : pixels)
    {
      rgb.push_back({color.r, color.g, color.b});
    }
    return example::WriteBmp24(path, rgb, Width, Height).has_value();
  }
};

bool Triangle(Canvas& canvas)
{
  namespace tri = samples::triangle;
  const auto Ps = MakePixelShader<tri::Shade>()(tri::Material());
  tri::Scene scene;
  return scene.Prepare(tri::Geometry(), Ps) == DrawResult::Success &&
         scene.RenderFrame(canvas.context, canvas.View(), Ps) ==
             DrawResult::Success &&
         canvas.Save("triangle.bmp");
}

bool CompareTexture(Canvas& canvas)
{
  const auto Texture = vertex::MakeChecker();
  if (!vertex::RenderTexture(canvas.context, canvas.View(), Texture, true) ||
      !canvas.Save("texture_perspective.bmp"))
  {
    return false;
  }
  canvas.Clear();
  return vertex::RenderTexture(canvas.context, canvas.View(), Texture, false) &&
         canvas.Save("texture_linear.bmp");
}

bool ComparePacked(Canvas& canvas)
{
  if (!vertex::RenderPacked(canvas.context, canvas.View(), true) ||
      !canvas.Save("packed.bmp"))
  {
    return false;
  }
  const Image Reference = canvas.pixels;
  canvas.Clear();
  if (!vertex::RenderPacked(canvas.context, canvas.View(), false) ||
      !canvas.Save("float.bmp"))
  {
    return false;
  }
  const auto Same = [](Color a, Color b)
  {
    return a.r == b.r && a.g == b.g && a.b == b.b;
  };
  return std::ranges::equal(Reference, canvas.pixels, Same);
}

bool AnimateArm(Canvas& canvas)
{
  vertex::ArmScene scene;
  if (!scene.Prepare())
  {
    return false;
  }
  constexpr int Frames = 12;
  for (int frame = 0; frame < Frames; ++frame)
  {
    canvas.Clear();
    char path[32];
    std::snprintf(path, sizeof(path), "arm_%02d.bmp", frame);
    if (!scene.RenderFrame(canvas.context, canvas.View(),
                           static_cast<float>(frame) / (Frames - 1)) ||
        !canvas.Save(path))
    {
      return false;
    }
  }
  return true;
}
}  // namespace

/// @brief アプリ側の描画サンプルをコマンドで選ぶ。
int main(int argc, char** argv)
{
  static Canvas canvas;
  canvas.Clear();
  const std::string_view Mode = argc == 2 ? argv[1] : "";
  bool ok = false;
  if (Mode == "triangle")
  {
    ok = Triangle(canvas);
  }
  else if (Mode == "texture")
  {
    ok = CompareTexture(canvas);
  }
  else if (Mode == "packed")
  {
    ok = ComparePacked(canvas);
  }
  else if (Mode == "arm")
  {
    ok = AnimateArm(canvas);
  }
  else
  {
    std::fputs("Usage: app_vertex_demo triangle|texture|packed|arm\n", stderr);
    return EXIT_FAILURE;
  }
  if (!ok)
  {
    std::fputs("描画またはBMP保存に失敗しました\n", stderr);
  }
  return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
