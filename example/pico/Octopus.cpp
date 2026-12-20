#include <samples/octopus/Octopus.hpp>
#include "SampleDisplay.hpp"

/// @brief 同じメッシュと動きを使い、LCDの出力と時計だけを定義する。
int main()
{
  using namespace usoralis;
  using namespace usoralis::example;
  namespace octopus = samples::octopus;
  static octopus::Mesh mesh;
  static octopus::Pose pose;
  static LcdPixels pixels;
  static LcdDepth depth;
  static RenderStorage<8192, 16> scratch;
  auto context = scratch.Context();

  octopus::BuildMesh(mesh);
  octopus::Scene<Rgb565> scene;
  if (!scene.Prepare(mesh))
  {
    return 1;
  }
  const auto Target = LcdView(pixels);
  const auto Depth = LcdDepthView(depth);
  pico::Display display(BoardDisplayConfig());
  constexpr uint64_t PeriodMicros = 3200000;
  const uint64_t Begin = time_us_64();
  for (;;)
  {
    const uint64_t elapsed = time_us_64() - Begin;
    const auto phase =
        static_cast<float>(elapsed % PeriodMicros) / PeriodMicros;
    const float pigment =
        static_cast<float>(elapsed % (PeriodMicros / 2)) / (PeriodMicros / 2);
    octopus::Animate(pose, phase);
    octopus::Clear(Target, Depth);
    if (!scene.RenderFrame(context, Target, Depth, pose, false, pigment))
    {
      return 1;
    }
    display.Present(pixels);
  }
}
