#include <samples/triangle/Triangle.hpp>
#include "../bmp/BmpWriter.hpp"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <vector>

/// @brief PC用のRGB888バッファをBMPへ保存する。
int main(int argc, char** argv)
{
  namespace tri = samples::triangle;
  using namespace usoralis;
  if (argc > 2)
  {
    std::fputs("usage: usoralis-triangle-bmp [output.bmp]\n", stderr);
    return EXIT_FAILURE;
  }
  constexpr int Width = 640, Height = 480;
  static std::array<Color, Width * Height> pixels;
  static RenderStorage<8192, 16> storage;
  auto ctx = storage.Context();
  const BufferView Target{pixels, Width, Height, Width};
  const auto Ps = MakePixelShader<tri::Shade>()(tri::Material());
  tri::Scene scene;
  pixels.fill(tri::Background());
  if (scene.Prepare(tri::Geometry(), Ps) != DrawResult::Success ||
      scene.RenderFrame(ctx, Target, Ps) != DrawResult::Success)
  {
    std::fputs("三角形の描画に失敗しました\n", stderr);
    return EXIT_FAILURE;
  }
  std::vector<example::Rgb8> rgb;
  rgb.reserve(pixels.size());
  for (const auto& pixel : pixels)
  {
    rgb.push_back({pixel.r, pixel.g, pixel.b});
  }
  const auto Result = example::WriteBmp24(argc == 2 ? argv[1] : "triangle.bmp",
                                          rgb, Width, Height);
  if (!Result)
  {
    std::fprintf(stderr, "%s\n",
                 example::BmpErrorMessage(Result.error()).data());
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
