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

/// @brief ホストが所有するRGB配列を、その解像度のまま保存する。
bool SaveImage(const char* path, std::span<const Color> pixels, int width,
               int height)
{
  std::vector<example::Rgb8> rgb;
  rgb.reserve(pixels.size());
  for (const Color& color : pixels)
  {
    rgb.push_back({color.r, color.g, color.b});
  }
  return example::WriteBmp24(path, rgb, width, height).has_value();
}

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
    return SaveImage(path, pixels, Width, Height);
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
  const auto& Texture = vertex::LandingPad();
  if (!SaveImage("texture_source.bmp", Texture.texels, vertex::Texture::Size,
                 vertex::Texture::Size) ||
      !vertex::RenderTexture(canvas.context, canvas.View(), Texture, true) ||
      !canvas.Save("texture_perspective.bmp"))
  {
    return false;
  }
  const Image Reference = canvas.pixels;
  canvas.Clear();
  if (!vertex::RenderTexture(canvas.context, canvas.View(), Texture, false) ||
      !canvas.Save("texture_linear.bmp"))
  {
    return false;
  }
  // 三角形の被覆は同じまま、UV補間だけが模様を変える。
  const auto isBackground = [](Color value)
  {
    return value.r == Background.r && value.g == Background.g &&
           value.b == Background.b;
  };
  size_t changed = 0;
  for (size_t i = 0; i < Reference.size(); ++i)
  {
    const auto a = Reference[i], b = canvas.pixels[i];
    if (isBackground(a) != isBackground(b))
    {
      return false;
    }
    changed += a.r != b.r || a.g != b.g || a.b != b.b;
  }
  return changed > 1000;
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
