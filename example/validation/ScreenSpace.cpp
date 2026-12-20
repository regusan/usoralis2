#include "../samples/screen_space/ScreenSpace.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace
{
using namespace usoralis;

void Write(const char* name, std::span<const Vec3> image, int width, int height)
{
  std::ofstream out(name, std::ios::binary);
  out << "P6\n" << width << ' ' << height << "\n255\n";
  for (auto c : image)
  {
    std::array<unsigned char, 3> bytes{};
    for (int i = 0; i < 3; ++i)
    {
      bytes[i] = static_cast<unsigned char>(
          std::lround(255 * std::sqrt(std::clamp(c[i], 0.0f, 1.0f))));
    }
    out.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
  }
  if (!out)
  {
    throw std::runtime_error("image write failed");
  }
}
}  // namespace

int main()
{
  namespace screen = samples::screen_space;
  using namespace usoralis;
  constexpr int Width = 400, Height = 270;
  constexpr size_t Count = Width * Height;
  const auto Geometry = screen::MakeGeometry();
  std::vector<screen::Material> current(Count), previous(Count);
  std::vector<Vec3> raw(Count), history(Count), resolved(Count);
  std::vector<uint16_t> depth(Count);
  RenderStorage<8192, 16> scratch;
  auto context = scratch.Context();
  screen::Statistics stats;
  const auto Output = [](screen::Stage stage, std::span<const Vec3> image)
  {
    constexpr const char* Files[] = {"screen-base.ppm",
                                     "screen-ssao.ppm",
                                     "screen-ssr.ppm",
                                     "screen-taa.ppm",
                                     "screen-taa-moving-base.ppm",
                                     "screen-taa-moving.ppm"};
    Write(Files[static_cast<size_t>(stage)], image, Width, Height);
  };
  if (!screen::RenderSequence(
          Geometry, Width, Height, context,
          {current, previous, raw, history, resolved, depth}, Output, stats))
  {
    return EXIT_FAILURE;
  }
  std::cout << "Moving TAA accepted: " << stats.accepted
            << "; rejected: " << stats.rejected << '\n';
  return EXIT_SUCCESS;
}
