/// @file DepthCutout.cpp
/// @brief 切り抜きの可視判定を先行させる二段描画例。
#include <iostream>
#include <samples/depth_cutout/DepthCutout.hpp>
#include <vector>
#include "BmpWriter.hpp"

namespace
{
using namespace samples::depth_cutout;
using usoralis::example::WriteBmp24;
constexpr int Width = 400;
constexpr int Height = 260;
constexpr std::size_t Count = Width * Height;
/// @brief 比較用の2画像が全画素で一致するか調べる。
bool Same(const std::vector<Rgb8>& a, const std::vector<Rgb8>& b)
{
  return std::ranges::equal(a, b,
                            [](Rgb8 a, Rgb8 b)
                            {
                              return a.red == b.red && a.green == b.green &&
                                     a.blue == b.blue;
                            });
}
#if defined(DEPTH_CUTOUT_NATIVE)
/// @brief レンダラーのdiscardと深度状態で本物の二段描画を行う。
bool CheckNative(RenderContext& context, const std::vector<Rgb8>& expected,
                 const std::vector<Rgb8>& expectedMask,
                 std::size_t expectedShadeCalls)
{
  std::vector<uint16_t> depths(Count, FarDepth);
  std::vector<Rgb8> shaded(Count, Background);
  std::vector<Rgb8> mask(Count, Background);
  std::size_t shadeCalls = 0;
  const DepthBufferView Depth{std::span{depths}, Width, Height, Width};
  const BufferView<Rgb8> Mask{std::span{mask}, Width, Height, Width};
  const BufferView<Rgb8> Shaded{std::span{shaded}, Width, Height, Width};

  if (!Prepass(context, Mask, Depth))
  {
    return false;
  }
  const auto DepthBeforeColor = depths;
  if (!ColorPass(context, Shaded, Depth, shadeCalls))
  {
    return false;
  }
  std::cout << "Native shade calls=" << shadeCalls << '\n';
  return depths == DepthBeforeColor && shadeCalls == expectedShadeCalls &&
         Same(expected, shaded) && Same(expectedMask, mask);
}
#endif
}  // namespace

/// @brief 前後に重なったカードを描き、先行可視判定と直接描画の一致を検証する。
int main()
{
  static RenderStorage<8192, 16> storage;
  auto context = storage.Context();
  std::vector<Candidate> candidates(Count);
  std::vector<Winner> visible(Count);
  std::vector<Rgb8> reference(Count, Background), resolved(Count, Background),
      mask(Count, Background);
  std::size_t directCalls = 0;
  std::size_t acceptedCalls = 0;

  const BufferView<Candidate> Target{std::span{candidates}, Width, Height,
                                     Width};
  std::array<std::size_t, 3> layerCounts{};
  if (!RenderFallback(context, Target, visible, reference, resolved, mask,
                      directCalls, acceptedCalls, layerCounts))
  {
    return 1;
  }
  std::cout << "direct shade calls=" << directCalls
            << ", visible shade calls=" << acceptedCalls << '\n'
            << "winner coverage=" << layerCounts[0] << ',' << layerCounts[1]
            << ',' << layerCounts[2] << '\n';
  if (!Same(reference, resolved) || acceptedCalls >= directCalls ||
      std::ranges::any_of(layerCounts,
                          [](std::size_t n)
                          {
                            return n == 0;
                          }))
  {
    std::cerr << "Comparison failed\n";
    return 1;
  }
#if defined(DEPTH_CUTOUT_NATIVE)
  if (!CheckNative(context, resolved, mask, acceptedCalls))
  {
    std::cerr << "Native prepass differs from reference\n";
    return 1;
  }
  std::cout << "Native prepass matches app reference\n";
#endif
  return WriteBmp24("depth-cutout-color.bmp", resolved, Width, Height) &&
                 WriteBmp24("depth-cutout-visibility.bmp", mask, Width, Height)
             ? 0
             : 1;
}
