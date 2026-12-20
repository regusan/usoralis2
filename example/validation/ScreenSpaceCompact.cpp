#include <samples/screen_space/Compact.hpp>

#include <cstdio>
#include <cstdlib>

namespace
{
namespace compact = samples::screen_space::compact;

/// @brief Pico版と同じRGB565を表示換算したPPMを保存する。
bool Write(const char* path, const compact::Image& image)
{
  auto* file = std::fopen(path, "wb");
  if (!file)
  {
    return false;
  }
  bool success = std::fprintf(file, "P6\n%d %d\n255\n", compact::Extent,
                              compact::Extent) > 0;
  for (const auto Value : image)
  {
    const auto C = compact::Unpack(compact::DisplayColor(Value));
    const unsigned char Bytes[] = {static_cast<unsigned char>(C.r * 255 + .5f),
                                   static_cast<unsigned char>(C.g * 255 + .5f),
                                   static_cast<unsigned char>(C.b * 255 + .5f)};
    if (std::fwrite(Bytes, 1, sizeof(Bytes), file) != sizeof(Bytes))
    {
      success = false;
      break;
    }
  }
  return std::fclose(file) == 0 && success;
}
}  // namespace

/// @brief 圧縮バッファでも本当に各エフェクトが作用することを確認する。
int main()
{
  static usoralis::RenderStorage<8192, 16> scratch;
  static compact::Buffers buffers;
  static compact::Image comparison;
  const auto Geometry = samples::screen_space::MakeGeometry();
  auto context = scratch.Context();
  compact::Statistics stats;
  bool saved = true;
  std::array<size_t, 3> changed{};
  const auto Output = [&](compact::View view, const compact::Image& image)
  {
    constexpr const char* Files[] = {"compact-base.ppm", "compact-ssao.ppm",
                                     "compact-ssr.ppm", "compact-taa-raw.ppm",
                                     "compact-taa-resolved.ppm"};
    switch (view)
    {
      case compact::View::Base:
      case compact::View::TemporalRaw:
        comparison = image;
        break;
      case compact::View::AmbientOcclusion:
      case compact::View::Reflection:
      case compact::View::TemporalResolved:
      {
        const unsigned Slot = view == compact::View::AmbientOcclusion ? 0
                              : view == compact::View::Reflection     ? 1
                                                                      : 2;
        for (int i = 0; i < compact::Pixels; ++i)
        {
          changed[Slot] += compact::DisplayColor(image[i]).value !=
                           compact::DisplayColor(comparison[i]).value;
        }
        if (view == compact::View::AmbientOcclusion)
        {
          comparison = image;
        }
        break;
      }
    }
    saved = Write(Files[static_cast<size_t>(view)], image) && saved;
  };

  if (!compact::Run(Geometry, context, buffers, Output, stats))
  {
    return EXIT_FAILURE;
  }
  std::printf("LCD differences: AO %zu, SSR %zu, final TAA %zu pixels\n",
              changed[0], changed[1], changed[2]);
  std::printf("TAA: %zu accepted, %zu rejected, %zu colors updated\n",
              stats.accepted, stats.rejected, stats.blended);
  return saved && changed[0] >= 20 && changed[1] >= 20 && changed[2] >= 4 &&
                 stats.ambientPixels && stats.reflectedPixels &&
                 stats.accepted && stats.rejected && stats.blended
             ? EXIT_SUCCESS
             : EXIT_FAILURE;
}
