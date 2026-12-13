#pragma once

// 公開APIとカーネルの境界で必要な内部型。直接includeしない。
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <type_traits>

namespace usoralis {
struct Framebuffer;
}

namespace usoralis::detail {

// 型ごとに異なるオブジェクトのアドレスをIDとして使う。
// 同一プログラム内でのみ有効。アセットへの永続化には使用しない。
using TypeId = const void*;
template <class T>
inline constexpr char TypeTag = 0;
template <class T>
constexpr TypeId TypeOf() {
  return &TypeTag<std::remove_cvref_t<T>>;
}

// 属性は値としてコピーできる型に限定する。型の事前登録は不要。
template <class T>
concept AttributeValue =
    std::is_trivially_copyable_v<T> && std::is_default_constructible_v<T> &&
    std::is_copy_assignable_v<T>;

struct AttributeDesc {
  std::string_view name;
  uint32_t hash;
  TypeId type;
  size_t size;
  size_t alignment;
};

// ---- 非テンプレートのMeshと動的リンク ----
// 1属性分の密なSoAビュー。要素間隔はdesc.sizeに等しい。
// dataはオブジェクト表現への参照。元の配列の要素数も保持する。
struct Stream {
  AttributeDesc desc;
  const std::byte* data;
  size_t count;
};

// ---- カーネルの境界（型消去） ----
// 頂点カーネルに渡す共通の実行情報。ユーザー型への依存はカーネル内に閉じ込める。
// outputはVS出力の宣言順。未使用属性のポインタはnullptrとする。
struct VertexJob {
  std::span<const Stream> input;
  std::span<std::byte* const> output;
  size_t count;
  // 実体はユーザーのUniform。カーネル内で元の型に戻す。
  const void* uniform;
};

// ラスタカーネルに渡す共通の実行情報。
// positionは必須のクリップ座標、varyingはPS入力順に照合済みの属性。
struct RasterJob {
  Stream position;
  std::span<const Stream> varying;
  std::span<const uint16_t> indices;
  const void* uniform;
  Framebuffer& target;
};
// VSの入出力インターフェースと専用頂点カーネルの入口。
struct VertexDesc {
  std::span<const AttributeDesc> input, output;
  void (*execute)(const VertexJob&);
};
// PSの入力インターフェースと専用ラスタカーネルの入口。
struct PixelDesc {
  std::span<const AttributeDesc> input;
  void (*execute)(const RasterJob&);
};
// Uniformを束縛した型消去済みシェーダー。Uniformの実体はコピーしない。
template <class Desc>
struct BoundShader {
  Desc shader;
  const void* uniform;
};
// 型付きの登録済みシェーダー。operator()は実行せずUniformの参照を束縛する。
template <class Desc, class U>
struct Shader {
  Desc desc;
  auto operator()(const U& u) const { return BoundShader<Desc>{desc, &u}; }
};

}  // namespace usoralis::detail
