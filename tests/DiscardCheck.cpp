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
  USORALIS_INTERPOLATION(Perspective) float mask;
};

struct VertexOutput
{
  Vec4 clipPosition;
  USORALIS_INTERPOLATION(Perspective) float mask;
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
        const auto Index =
            static_cast<size_t>(y) * Stride + static_cast<size_t>(x);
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
/// @brief 比較と書き込みの独立性を、両ラスタ経路で検証する。
void CheckDepthState(bool fallback)
{
  constexpr int Width = 12, Height = 6;
  constexpr uint16_t Incoming = 32768;
  constexpr uint32_t Painted = 10;
  std::array<uint32_t, Width * Height> color{};
  std::array<uint16_t, Width * Height> depth{};
  const BufferView Target{color, Width, Height, Width};
  const DepthBufferView Depth{depth, Width, Height, Width};
  const float Scale = fallback ? 2048.0f : 1.0f;
  const Vec4 Clip[] = {{-Scale, Scale, 0, 1},
                       {Scale, Scale, 0, 1},
                       {-Scale, -Scale, 0, 1},
                       {Scale, -Scale, 0, 1}};
  const Stream Streams[] = {SoA("clipPosition", Clip)};
  const uint16_t Indices[] = {0, 1, 2, 2, 1, 3};
  const Empty Uniform{};
  const auto Vs = MakeVertexShader<PassVertex>()(Uniform);
  const auto Ps = MakePixelShader<Fill>()(Painted);

  RenderStorage<2048, 16> storage;
  auto context = storage.Context();
  Pipeline pipeline;
  MeshBinding binding;
  if (PreparePipeline(pipeline, Vs, Ps) != DrawResult::Success ||
      BindMesh(binding, pipeline, {Streams, Indices, 4}) != DrawResult::Success)
  {
    std::abort();
  }

  struct Case
  {
    DepthState state;
    uint16_t stored;
    bool passes;
  };
  using C = DepthCompare;
  const Case Cases[] = {
      {{C::Never, true}, 0xffffu, false},
      {{C::Less, true}, 0xffffu, true},
      {{C::Less, false}, 0xffffu, true},
      {{C::Less, true}, Incoming, false},
      {{C::LessEqual, false}, Incoming, true},
      {{C::Equal, false}, Incoming, true},
      {{C::Equal, false}, 0xffffu, false},
      {{C::NotEqual, true}, 0, true},
      {{C::NotEqual, true}, Incoming, false},
      {{C::GreaterEqual, false}, Incoming, true},
      {{C::Greater, true}, 0, true},
      {{C::Greater, true}, Incoming, false},
      {{C::Always, true}, 0, true},
      {{C::Always, false}, 0, true},
  };
  for (const auto& test : Cases)
  {
    color.fill(0);
    depth.fill(test.stored);
    if (Draw(context, pipeline, binding, Vs, Ps, Target, &Depth, std::nullopt,
             test.state) != DrawResult::Success)
    {
      std::abort();
    }
    const uint32_t ExpectedColor = test.passes ? Painted : 0;
    const uint16_t ExpectedDepth =
        test.passes && test.state.write ? Incoming : test.stored;
    for (size_t i = 0; i < color.size(); ++i)
    {
      if (color[i] != ExpectedColor || depth[i] != ExpectedDepth)
      {
        std::abort();
      }
    }
  }

  color.fill(0);
  depth.fill(0);
  if (Draw(context, pipeline, binding, Vs, Ps, Target, &Depth, std::nullopt,
           {static_cast<C>(255), true}) != DrawResult::InvalidDepthState ||
      !std::ranges::all_of(color,
                           [](uint32_t v)
                           {
                             return v == 0;
                           }) ||
      !std::ranges::all_of(depth,
                           [](uint16_t v)
                           {
                             return v == 0;
                           }) ||
      Draw(context, pipeline, binding, Vs, Ps, Target, nullptr, std::nullopt,
           {C::Never, true}) != DrawResult::Success ||
      std::ranges::count(color, Painted) != Width * Height ||
      !std::ranges::all_of(depth,
                           [](uint16_t v)
                           {
                             return v == 0;
                           }))
  {
    std::abort();
  }

  // 破棄可能なPSでも深度の読み取り専用モードを保つ。
  size_t calls = 0;
  const MaskUniform Masked{Painted, &calls};
  const auto PsMask = MakePixelShader<Mask>()(Masked);
  color.fill(0);
  depth.fill(0xffffu);
  if (PreparePipeline(pipeline, Vs, PsMask) != DrawResult::Success ||
      BindMesh(binding, pipeline, {Streams, Indices, 4}) !=
          DrawResult::Success ||
      Draw(context, pipeline, binding, Vs, PsMask, Target, &Depth, std::nullopt,
           {C::Less, false}) != DrawResult::Success ||
      !std::ranges::all_of(depth,
                           [](uint16_t v)
                           {
                             return v == 0xffffu;
                           }) ||
      std::ranges::count(color, Painted) != Width * Height / 2 || calls == 0)
  {
    std::abort();
  }
}
}  // namespace

int main()
{
  CheckDiscard(false);
  CheckDiscard(true);
  CheckDepthState(false);
  CheckDepthState(true);
}
