#pragma once

#include <algorithm>
#include <usoralis/Renderer.hpp>

namespace usoralis::example
{

// ---- ユーザーが定義するシェーダー ----
/// @brief サンプルで使うGLMのUV座標。
using Uv = glm::vec2;

/// @brief サンプル頂点シェーダーの入力。
struct VertexIn
{
  Vec2 position;
  Uv uv;
};
/// @brief サンプル頂点シェーダーの出力。
struct VertexOut
{
  Vec4 clipPosition;
  Uv uv;
  float light;
  uint32_t id;
};
/// @brief 透視補正付きUVシェーダーの入力。
struct UvIn
{
  USORALIS_INTERPOLATION(Perspective) Uv uv;
};
/// @brief 線形補間とFlat補間を用いるシェーダーの入力。
struct LitIn
{
  USORALIS_INTERPOLATION(NoPerspective) float light;
  USORALIS_INTERPOLATION(Flat) uint32_t id;
};
/// @brief サンプル頂点シェーダーのUniform。
struct VertexUniform
{
  float offsetX;
  uint32_t id;
};
/// @brief サンプルピクセルシェーダーのUniform。
struct PixelUniform
{
  float brightness;
};

/// @brief サンプル頂点をクリップ座標に変換する。
inline VertexOut VertexMain(const VertexIn& in, const VertexUniform& u)
{
  float w = 1.0f + 0.5f * in.uv.y;
  return {{(in.position.x + u.offsetX) * w, in.position.y * w, 0, w},
          in.uv,
          0.2f + 0.8f * in.uv.y,
          u.id};
}

// UVを透視補正付きで補間し、チェッカーボードを描画する。
/// @brief UV座標からチェッカーボード色を生成する。
inline Color UvMain(const UvIn& in, const PixelUniform& u)
{
  int x = int(in.uv.x * 8), y = int(in.uv.y * 8);
  auto gray = static_cast<uint8_t>(std::clamp(u.brightness, 0.0f, 1.0f) *
                                   (((x + y) & 1) ? 235.0f : 55.0f));
  return {gray, gray, gray};
}

/// @brief 深度なしのチェッカー。補間器は三角形ごとに一度だけ用意する。
template <class Pixel>
void RasterUv(const ScreenTriangle<UvIn>& tri,
              const RasterContext<Pixel, PixelUniform>& ctx)
{
  const auto Sample = tri.MakeInterpolator();
  tri.ForEachSpan(ctx.bounds,
                  [&](int y, int left, int right)
                  {
                    auto row = ctx.target.pixels.subspan(
                        static_cast<size_t>(y) * ctx.target.stride);
                    for (int x = left; x < right; ++x)
                    {
                      row[x] = Pixel{UvMain(Sample(x, y), ctx.uniform)};
                    }
                  });
}

// 明るさは線形補間、IDはFlat補間する。
/// @brief 明るさとIDに応じた色を生成する。
inline Color LitMain(const LitIn& in, const PixelUniform& u)
{
  auto level = std::clamp(in.light * u.brightness, 0.0f, 1.0f);
  auto gray = static_cast<uint8_t>(level * 255);
  return in.id == 2 ? Color{gray, gray, gray} : Color{255, 0, 255};
}

// ---- シェーダー登録 ----
inline constexpr auto Vertex = MakeVertexShader<VertexMain>();
inline constexpr auto PixelUv = MakePixelShader<UvMain>();
inline constexpr auto PixelLit = MakePixelShader<LitMain>();

}  // namespace usoralis::example
