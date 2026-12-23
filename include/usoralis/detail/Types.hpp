#pragma once

// 公開APIとカーネルの境界で必要な内部型。直接includeしない。
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <type_traits>

namespace usoralis
{
template <class Pixel>
struct BufferView;
using DepthBufferView = BufferView<uint16_t>;

/// @brief D16に量子化した入力値とバッファ値の比較。
enum class DepthCompare : uint8_t
{
  Never,
  Less,
  LessEqual,
  Equal,
  NotEqual,
  GreaterEqual,
  Greater,
  Always
};

/// @brief 深度比較と、通過時に深度を書き込むかを指定する。
struct DepthState
{
  DepthCompare compare = DepthCompare::Less;
  bool write = true;
};
}  // namespace usoralis

namespace usoralis::detail
{

/// @brief 型ごとに異なるオブジェクトのアドレスをIDとして使う。
/// @note 同一プログラム内でのみ有効。アセットへの永続化には使用しない。
using TypeId = const void*;
template <class T>
inline constexpr char TypeTag = 0;
/// @brief 型固有のプログラム内IDを取得する。
template <class T>
constexpr TypeId TypeOf()
{
  return &TypeTag<std::remove_cvref_t<T>>;
}

/// @brief 値としてコピーできる属性型。型の事前登録は不要。
template <class T>
concept AttributeValue =
    std::is_trivially_copyable_v<T> && std::is_default_constructible_v<T> &&
    std::is_copy_assignable_v<T>;

/// @brief 属性照合に用いる記述子。
struct AttributeDesc
{
  std::string_view name;
  uint32_t hash;
  TypeId type;
  size_t size;
  size_t alignment;
};

// ---- 非テンプレートのMeshと動的リンク ----
// 1属性分の密なSoAビュー。要素間隔はdesc.sizeに等しい。
// dataはオブジェクト表現への参照。元の配列の要素数も保持する。
/// @brief 単一の密なSoA属性配列を参照する。
struct Stream
{
  AttributeDesc desc;
  const std::byte* data;
  size_t count;
};

// ---- カーネルの境界（型消去） ----
// 頂点カーネルに渡す共通の実行情報。ユーザー型への依存はカーネル内に閉じ込める。
// outputはVS出力の宣言順。未使用属性のポインタはnullptrとする。
/// @brief 頂点カーネルの実行情報。
struct VertexJob
{
  std::span<const Stream> input;
  std::span<std::byte* const> output;
  size_t count;
  // 実体はユーザーのUniform。カーネル内で元の型に戻す。
  const void* uniform;
  size_t first = 0;
  size_t outputFirst = 0;
};

/// @brief Drawから専用カーネルへ渡す型消去済みのカラーターゲット。
struct RenderTarget
{
  void* data;
  size_t size;
  int width;
  int height;
  size_t stride;
};

// ラスタカーネルに渡す共通の実行情報。
// positionは必須のクリップ座標、varyingはPS入力順に照合済みの属性。
/// @brief 描画範囲の半開区間。
struct RasterBounds
{
  int x0, x1, y0, y1;
};

/// @brief ビューポート座標変換と、実際に書き込める範囲。
struct RasterRegion
{
  int x, y, width, height;
  RasterBounds bounds;
};

/// @brief ターゲット全体へ描画する領域を作る。
constexpr RasterRegion FullRegion(int width, int height)
{
  return {0, 0, width, height, {0, width, 0, height}};
}

using DepthPredicate = bool (*)(const uint16_t*, uint16_t);

/// @brief 非既定の深度処理。compareがnullptrなら既定の経路を使う。
struct DepthOperation
{
  DepthPredicate compare = nullptr;
  bool write = true;
};

/// @brief ラスタカーネルの実行情報。
struct RasterJob
{
  Stream position;
  std::span<const Stream> varying;
  std::span<const uint16_t> indices;
  const void* uniform;
  const RenderTarget& target;
  const RasterRegion& region;
  const DepthBufferView* depth = nullptr;
  DepthOperation depthOperation{};
  DepthState depthState{};
};
// VSの入出力インターフェースと専用頂点カーネルの入口。
/// @brief 頂点シェーダーのインターフェースと実行入口。
struct VertexDesc
{
  std::span<const AttributeDesc> input, output;
  void (*execute)(const VertexJob&);
};
// PSの入力インターフェースと専用ラスタカーネルの入口。
/// @brief ピクセルシェーダーのインターフェースと実行入口。
struct PixelDesc
{
  std::span<const AttributeDesc> input;
  void (*execute)(const RasterJob&);
};
// Uniformを束縛した型消去済みシェーダー。Uniformの実体はコピーしない。
/// @brief Uniformを参照として束縛したシェーダー。
template <class Desc, class Output = void>
struct BoundShader
{
  Desc shader;
  const void* uniform;
};
// 型付きの登録済みシェーダー。operator()は実行せずUniformの参照を束縛する。
/// @brief Uniformの型を保持する登録済みシェーダー。
template <class Desc, class U, class Output = void>
struct Shader
{
  Desc desc;
  /// @brief Uniformをコピーせず参照として束縛する。
  /// @param u Uniformの実体。
  /// @return 束縛済みシェーダー。
  auto operator()(const U& u) const
  {
    return BoundShader<Desc, Output>{desc, &u};
  }
};

}  // namespace usoralis::detail
