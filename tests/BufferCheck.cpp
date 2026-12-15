#include <usoralis/Renderer.hpp>

#include <algorithm>
#include <cstdlib>
#include <limits>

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

/// @brief テスト用のクリップ座標をそのまま渡す。
Vertex PassVertex(const Vertex& in, const Empty&)
{
  return in;
}

/// @brief RGB888を返す。
Color ShadeColor(const Empty&, const Color& color)
{
  return color;
}

/// @brief 色とは無関係な整数画素を返す。
uint32_t ShadeId(const Empty&, const uint32_t& id)
{
  return id;
}

template <class Pixel, class Ps>
concept CanDraw = requires(RenderContext& context, const Pipeline& pipeline,
                           const MeshBinding& binding, BoundVertexShader vs,
                           Ps ps, BufferView<Pixel> target) {
  Draw(context, pipeline, binding, vs, ps, target);
};

static_assert(CanDraw<Color, BoundPixelShader<Color>>);
static_assert(!CanDraw<Rgb565, BoundPixelShader<Color>>);
static_assert(!CanDraw<uint32_t, BoundPixelShader<Color>>);

/// @brief 画素の比較。RGB888の演算子は実装に要求しない。
template <class Pixel>
bool Equal(Pixel a, Pixel b)
{
  if constexpr (std::same_as<Pixel, Color>)
  {
    return a.r == b.r && a.g == b.g && a.b == b.b;
  }
  else
  {
    return a == b;
  }
}

/// @brief サブビューの本体のみ書き、カラーと深度の異なる余白を保持する。
template <int Width, int Height, auto Main, class Pixel>
void CheckView(Pixel sentinel, Pixel fill)
{
  constexpr size_t ColorStride = Width + 5;
  constexpr size_t DepthStride = Width + 3;
  constexpr size_t ColorOffset = 3, DepthOffset = 2;
  constexpr size_t ColorUsed = (Height - 1) * ColorStride + Width;
  constexpr size_t DepthUsed = (Height - 1) * DepthStride + Width;
  constexpr uint16_t DepthClear = 0xffffu, DepthSentinel = 0x1234u;
  std::array<Pixel, ColorOffset + ColorUsed + 1> color;
  color.fill(sentinel);
  std::array<uint16_t, DepthOffset + DepthUsed + 1> depth;
  depth.fill(DepthSentinel);
  for (int y = 0; y < Height; ++y)
  {
    std::fill_n(depth.begin() + DepthOffset + y * DepthStride, Width,
                DepthClear);
  }
  const BufferView Target{std::span(color).subspan(ColorOffset, ColorUsed),
                          Width, Height, ColorStride};
  const DepthBufferView Depth{std::span(depth).subspan(DepthOffset, DepthUsed),
                              Width, Height, DepthStride};
  const Vec4 Clip[] = {
      {-1, 1, 0, 1}, {1, 1, 0, 1}, {-1, -1, 0, 1}, {1, -1, 0, 1}};
  const Stream Streams[] = {SoA("clipPosition", Clip)};
  const uint16_t Indices[] = {0, 1, 2, 2, 1, 3};
  const Mesh Quad{Streams, Indices, 4};
  const Empty Uniform{};
  constexpr auto VertexShader = MakeVertexShader<PassVertex>();
  constexpr auto PixelShader = MakePixelShader<Main>();
  const auto Vs = VertexShader(Uniform);
  const auto Ps = PixelShader(fill);
  RenderStorage<2048, 16> storage;
  auto context = storage.Context();
  Pipeline pipeline;
  MeshBinding binding;
  if (PreparePipeline(pipeline, Vs, Ps) != DrawResult::Success ||
      BindMesh(binding, pipeline, Quad) != DrawResult::Success)
  {
    std::abort();
  }

  const DepthBufferView DepthWrong{Depth.pixels, Width, Height - 1,
                                   DepthStride};
  const DepthBufferView DepthShort{Depth.pixels.first(DepthUsed - 1), Width,
                                   Height, DepthStride};
  const BufferView<Pixel> Bad[] = {
      BufferView{Target.pixels.first(ColorUsed - 1), Width, Height,
                 ColorStride},
      BufferView{Target.pixels, Width, Height, Width - 1},
      BufferView{Target.pixels, Width, Height,
                 std::numeric_limits<size_t>::max()},
      BufferView{Target.pixels, Width, 0, ColorStride},
      BufferView{Target.pixels, -1, Height, ColorStride},
  };
  const auto DepthBefore = depth;
  for (const auto& invalid : Bad)
  {
    if (Draw(context, pipeline, binding, Vs, Ps, invalid, &Depth) !=
        DrawResult::InvalidTarget)
    {
      std::abort();
    }
  }
  if (Draw(context, pipeline, binding, Vs, Ps, Target, &DepthWrong) !=
          DrawResult::InvalidTarget ||
      Draw(context, pipeline, binding, Vs, Ps, Target, &DepthShort) !=
          DrawResult::InvalidTarget ||
      !std::ranges::all_of(color,
                           [&](Pixel p)
                           {
                             return Equal(p, sentinel);
                           }) ||
      depth != DepthBefore ||
      Draw(context, pipeline, binding, Vs, Ps, Target, &Depth) !=
          DrawResult::Success)
  {
    std::abort();
  }

  for (size_t i = 0; i < color.size(); ++i)
  {
    const bool Written = i >= ColorOffset && i < ColorOffset + ColorUsed &&
                         (i - ColorOffset) % ColorStride < Width;
    if (!Equal(color[i], Written ? fill : sentinel))
    {
      std::abort();
    }
  }
  for (size_t i = 0; i < depth.size(); ++i)
  {
    const bool Written = i >= DepthOffset && i < DepthOffset + DepthUsed &&
                         (i - DepthOffset) % DepthStride < Width;
    if (depth[i] != (Written ? 32768u : DepthSentinel))
    {
      std::abort();
    }
  }
}
/// @brief 部分ビューポートを別バッファの同じ投影と比較する。
void CheckViewport(bool fallback)
{
  constexpr int Width = 13, Height = 9, Stride = Width + 2;
  constexpr int ViewWidth = 7, ViewHeight = 5;
  constexpr auto VertexShader = MakeVertexShader<PassVertex>();
  constexpr auto PixelShader = MakePixelShader<ShadeId>();
  constexpr uint32_t Shaded = 42;
  constexpr uint16_t ClearDepth = 0xffffu;
  const Empty Uniform{};
  const auto Vs = VertexShader(Uniform);
  const auto Ps = PixelShader(Shaded);
  const float Scale = fallback ? 2048.0f : 1.0f;
  const Vec4 Clip[] = {
      {-Scale, Scale, 0, 1}, {Scale, Scale, 0, 1}, {-Scale, -Scale, 0, 1}};
  const uint16_t Indices[] = {0, 1, 2};
  const Stream Streams[] = {SoA("clipPosition", Clip)};
  const Mesh Triangle{Streams, Indices, 3};
  Pipeline pipeline;
  MeshBinding binding;
  RenderStorage<2048, 16> storage;
  auto context = storage.Context();
  if (PreparePipeline(pipeline, Vs, Ps) != DrawResult::Success ||
      BindMesh(binding, pipeline, Triangle) != DrawResult::Success)
  {
    std::abort();
  }

  std::array<uint32_t, ViewWidth * ViewHeight> reference{};
  std::array<uint16_t, ViewWidth * ViewHeight> referenceDepth;
  referenceDepth.fill(ClearDepth);
  const BufferView Reference{reference, ViewWidth, ViewHeight, ViewWidth};
  const DepthBufferView ReferenceDepth{referenceDepth, ViewWidth, ViewHeight,
                                       ViewWidth};
  if (Draw(context, pipeline, binding, Vs, Ps, Reference, &ReferenceDepth) !=
          DrawResult::Success ||
      std::ranges::count(reference, Shaded) <= 0 ||
      std::ranges::count(reference, uint32_t{0}) <= 0)
  {
    std::abort();
  }

  std::array<uint32_t, Stride * Height> pixels{};
  std::array<uint16_t, Stride * Height> depth;
  depth.fill(ClearDepth);
  const BufferView Target{pixels, Width, Height, Stride};
  const DepthBufferView Depth{depth, Width, Height, Stride};
  const Viewport Cases[] = {
      {3, 2, ViewWidth, ViewHeight},
      {-2, -1, ViewWidth, ViewHeight},
      {9, 6, ViewWidth, ViewHeight},
      {std::numeric_limits<int>::max() - 1, 0, ViewWidth, ViewHeight},
      {std::numeric_limits<int>::min(), 0, ViewWidth, ViewHeight}};
  for (auto viewport : Cases)
  {
    pixels.fill(0);
    depth.fill(ClearDepth);
    if (Draw(context, pipeline, binding, Vs, Ps, Target, &Depth, viewport) !=
        DrawResult::Success)
    {
      std::abort();
    }
    for (int y = 0; y < Height; ++y)
    {
      for (int x = 0; x < Stride; ++x)
      {
        const auto LocalX = static_cast<int64_t>(x) - viewport.x;
        const auto LocalY = static_cast<int64_t>(y) - viewport.y;
        const bool Inside = x < Width && LocalX >= 0 && LocalX < ViewWidth &&
                            LocalY >= 0 && LocalY < ViewHeight;
        const auto Index = y * Stride + x;
        const auto Ref = LocalY * ViewWidth + LocalX;
        if (pixels[Index] != (Inside ? reference[Ref] : 0u) ||
            depth[Index] != (Inside ? referenceDepth[Ref] : ClearDepth))
        {
          std::abort();
        }
      }
    }
  }
  if (Draw(context, pipeline, binding, Vs, Ps, Target, &Depth,
           Viewport{3, 2, 0, ViewHeight}) != DrawResult::InvalidViewport ||
      !std::ranges::all_of(pixels,
                           [](uint32_t p)
                           {
                             return p == 0;
                           }) ||
      !std::ranges::all_of(depth,
                           [](uint16_t z)
                           {
                             return z == ClearDepth;
                           }))
  {
    std::abort();
  }
}
}  // namespace

/// @brief 実行入口。
int main()
{
  CheckView<12, 9, ShadeColor>(Color{9, 7, 5}, Color{127, 63, 31});
  CheckView<7, 11, ShadeId>(0x11111111u, 0xa5b6c7d8u);
  CheckViewport(false);
  CheckViewport(true);
}
