#include <usoralis/Renderer.hpp>

#include <algorithm>
#include <concepts>
#include <cstdlib>
#include <optional>

using namespace usoralis;

namespace
{
struct Empty
{
};

struct Vertex
{
  Vec4 clipPosition;
};

struct Varying
{
  USORALIS_INTERPOLATION(NoPerspective) float mask;
};

struct VertexOutput
{
  Vec4 clipPosition;
  USORALIS_INTERPOLATION(NoPerspective) float mask;
};

struct MaskUniform
{
  uint32_t color;
  size_t* calls;
};

/// @brief 画面の左半分と右半分を見分けられる属性を渡す。
VertexOutput PassVertex(const Vertex& in, const Empty&)
{
  return {in.clipPosition, in.clipPosition.x};
}

/// @brief 左側の画素を破棄する。
std::optional<uint32_t> Mask(const Varying& in, const MaskUniform& u)
{
  ++*u.calls;
  if (in.mask < 0)
  {
    return std::nullopt;
  }
  return u.color;
}

/// @brief 固定色を書き込む。
uint32_t Fill(const Empty&, const uint32_t& color)
{
  return color;
}

/// @brief 両ラスタ経路で破棄・早期深度比較・深度なし描画を検証する。
void CheckDiscard(bool fallback)
{
  constexpr int Width = 12, Height = 6, Stride = Width + 4;
  constexpr uint32_t Clear = 0, Front = 10, Back = 20;
  constexpr uint16_t ClearDepth = 0xffffu, FrontDepth = 16384,
                     BackDepth = 49151;
  std::array<uint32_t, Stride * Height> color{};
  std::array<uint16_t, Stride * Height> depth;
  const BufferView Target{color, Width, Height, Stride};
  const DepthBufferView Depth{depth, Width, Height, Stride};
  const float Scale = fallback ? 2048.0f : 1.0f;
  const Vec4 ClipFront[] = {{-Scale, Scale, -0.5f, 1},
                            {Scale, Scale, -0.5f, 1},
                            {-Scale, -Scale, -0.5f, 1},
                            {Scale, -Scale, -0.5f, 1}};
  const Vec4 ClipBack[] = {{-Scale, Scale, 0.5f, 1},
                           {Scale, Scale, 0.5f, 1},
                           {-Scale, -Scale, 0.5f, 1},
                           {Scale, -Scale, 0.5f, 1}};
  const Vec4 ClipHidden[] = {{-Scale, Scale, 0.75f, 1},
                             {Scale, Scale, 0.75f, 1},
                             {-Scale, -Scale, 0.75f, 1},
                             {Scale, -Scale, 0.75f, 1}};
  const Stream FrontStreams[] = {SoA("clipPosition", ClipFront)};
  const Stream BackStreams[] = {SoA("clipPosition", ClipBack)};
  const Stream HiddenStreams[] = {SoA("clipPosition", ClipHidden)};
  const uint16_t Indices[] = {0, 1, 2, 2, 1, 3};
  const Empty Uniform{};
  size_t calls = 0;
  const MaskUniform Masked{Front, &calls};
  const auto Vs = MakeVertexShader<PassVertex>()(Uniform);
  const auto PsMask = MakePixelShader<Mask>()(Masked);
  const auto PsFill = MakePixelShader<Fill>()(Back);
  static_assert(std::same_as<decltype(MakePixelShader<Mask>()(Masked)),
                             BoundPixelShader<uint32_t>>);

  RenderStorage<2048, 16> storage;
  auto context = storage.Context();
  Pipeline maskPipeline, fillPipeline;
  MeshBinding front, back, hidden;
  if (PreparePipeline(maskPipeline, Vs, PsMask) != DrawResult::Success ||
      PreparePipeline(fillPipeline, Vs, PsFill) != DrawResult::Success ||
      BindMesh(front, maskPipeline, {FrontStreams, Indices, 4}) !=
          DrawResult::Success ||
      BindMesh(back, fillPipeline, {BackStreams, Indices, 4}) !=
          DrawResult::Success ||
      BindMesh(hidden, maskPipeline, {HiddenStreams, Indices, 4}) !=
          DrawResult::Success)
  {
    std::abort();
  }

  auto check = [&](uint32_t leftColor, uint16_t leftDepth, uint16_t rightDepth)
  {
    for (int y = 0; y < Height; ++y)
    {
      for (int x = 0; x < Stride; ++x)
      {
        const auto Index = static_cast<size_t>(y * Stride + x);
        const uint32_t ExpectedColor = x >= Width      ? Clear
                                       : x < Width / 2 ? leftColor
                                                       : Front;
        const uint16_t ExpectedDepth = x >= Width      ? ClearDepth
                                       : x < Width / 2 ? leftDepth
                                                       : rightDepth;
        if (color[Index] != ExpectedColor || depth[Index] != ExpectedDepth)
        {
          std::abort();
        }
      }
    }
  };

  depth.fill(ClearDepth);
  if (Draw(context, maskPipeline, front, Vs, PsMask, Target, &Depth) !=
          DrawResult::Success ||
      calls == 0)
  {
    std::abort();
  }
  check(Clear, ClearDepth, FrontDepth);
  if (Draw(context, fillPipeline, back, Vs, PsFill, Target, &Depth) !=
      DrawResult::Success)
  {
    std::abort();
  }
  check(Back, BackDepth, FrontDepth);
  calls = 0;
  if (Draw(context, maskPipeline, hidden, Vs, PsMask, Target, &Depth) !=
          DrawResult::Success ||
      calls != 0)
  {
    std::abort();
  }
  check(Back, BackDepth, FrontDepth);

  color.fill(Clear);
  depth.fill(ClearDepth);
  if (Draw(context, fillPipeline, back, Vs, PsFill, Target) !=
          DrawResult::Success ||
      Draw(context, maskPipeline, front, Vs, PsMask, Target) !=
          DrawResult::Success ||
      calls == 0)
  {
    std::abort();
  }
  check(Back, ClearDepth, ClearDepth);
}
}  // namespace

int main()
{
  CheckDiscard(false);
  CheckDiscard(true);
}
