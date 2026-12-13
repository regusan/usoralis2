#pragma once

#include <algorithm>
#include <usoralis/Renderer.hpp>

namespace usoralis::example
{

// ---- ユーザーが定義するシェーダー ----
// ライブラリに登録していないユーザー独自のUV型。
/// @brief サンプル用のユーザー定義UV型。
struct Uv
{
  float x, y;
};
/// @brief UVを成分ごとに加算する。
inline Uv operator+(Uv a, Uv b)
{
  return {a.x + b.x, a.y + b.y};
}
/// @brief UVにスカラーを乗算する。
inline Uv operator*(Uv a, float b)
{
  return {a.x * b, a.y * b};
}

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
// clang-format off
/// @brief 透視補正付きUVシェーダーの入力。
struct UvIn
{
  [[=Perspective]] Uv uv;
};
// clang-format on
// clang-format off
/// @brief 線形補間とFlat補間を用いるシェーダーの入力。
struct LitIn
{
  [[=NoPerspective]] float light;
  [[=Flat]] uint32_t id;
};
// clang-format on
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
                                   (((x + y) & 1) ? 235 : 55));
  return {gray, gray, gray};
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
