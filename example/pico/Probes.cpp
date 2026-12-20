#include <samples/probes/Probes.hpp>
#include "SampleDisplay.hpp"

/// @brief 八面体のワイヤー線、または同値になるD16深度を表示する。
int main()
{
  using namespace usoralis;
  using namespace usoralis::example;
  namespace probes = samples::probes;
  static LcdPixels pixels;
  static LcdDepth depth;
  static RenderStorage<4096, 16> scratch;
  auto context = scratch.Context();
  pixels.fill({18, 26, 39});
  depth.fill(0xffffu);
  const probes::Target Target{context, LcdView(pixels), LcdDepthView(depth)};
#if defined(SAMPLE_PROBE_WIRE)
  const auto Geometry = probes::MakeWire(LcdWidth, LcdHeight);
  if (!probes::Wireframe(Target, Geometry))
#else
  if (!probes::Precision(Target))
#endif
  {
    return 1;
  }
  ShowFrame(pixels);
}
