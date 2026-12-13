#pragma once

// uSoralis2の描画API。
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include "detail/Types.hpp"

namespace usoralis {

// サンプルで必要な最小限のベクトル型。
struct Vec2 {
  float x, y;
};
struct Vec4 {
  float x, y, z, w;
};
inline Vec2 operator+(Vec2 a, Vec2 b) { return {a.x + b.x, a.y + b.y}; }
inline Vec2 operator*(Vec2 a, float b) { return {a.x * b, a.y * b}; }

// PixelInのメンバー単位で指定する補間方式。
// Perspective: 透視補正あり / NoPerspective: 画面空間で線形 / Flat:
// 第1頂点の値。
enum class Interpolation { Perspective, NoPerspective, Flat };
using enum Interpolation;

// ユーザーが扱うSoAビュー。属性のメタデータは内部型に隠す。
using Stream = detail::Stream;
// 頂点型をテンプレート引数に持たないMesh。属性の種類や順序が異なっても同じ型。
// 頂点・インデックス・属性配列の実体は呼び出し側が描画完了まで保持する。
struct Mesh {
  std::span<const Stream> attributes;
  std::span<const uint16_t> indices;
  size_t vertexCount;
};

// 画面出力用のRGB888。
struct Color {
  uint8_t r, g, b;
};

// Host検証用の固定サイズのフレームバッファ。
struct Framebuffer {
  static constexpr int Width = 320, Height = 240;
  std::array<Color, Width * Height> pixels{};
};

// Uniformの実体はDrawが完了するまで呼び出し側が保持する。
using BoundVertexShader = detail::BoundShader<detail::VertexDesc>;
using BoundPixelShader = detail::BoundShader<detail::PixelDesc>;

// 頂点配列をコピーせず、SoAビューを生成する。
template <detail::AttributeValue T, size_t N>
Stream SoA(std::string_view name, const T (&data)[N]);

// シェーダーの型解析・専用カーネル生成はコンパイル時に行う。
template <auto Main>
constexpr auto MakeVertexShader();
template <auto Main>
constexpr auto MakePixelShader();

// 動的リンクと描画制御。実装はRenderer.cppに置く。
void Draw(const Mesh& mesh, BoundVertexShader vs, BoundPixelShader ps,
          Framebuffer& target);

}  // namespace usoralis

// ユーザー定義型でインスタンス化するテンプレートの実装。
#include "detail/Shader.inl"
