#pragma once

// uSoralis2の描画API。
#include <array>
#include <cstddef>
#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include "PixelFormats.hpp"
#include "detail/Types.hpp"

// 静的解析時のみC++26のアノテーション構文を除外する。
#if defined(USORALIS_STATIC_ANALYSIS)
#if !defined(__clang__)
#error "USORALIS_STATIC_ANALYSIS requires Clang"
#endif
#define USORALIS_INTERPOLATION(Mode)
#else
#define USORALIS_INTERPOLATION(Mode) [[= Mode]]
#endif

namespace usoralis
{

/// @brief 2成分のGLM浮動小数点ベクトル。
using Vec2 = glm::vec2;
/// @brief 3成分のGLM浮動小数点ベクトル。
using Vec3 = glm::vec3;
/// @brief 4成分のGLM浮動小数点ベクトル。
using Vec4 = glm::vec4;

// SoA属性と頂点キャッシュは、パディングのないGLM型をバイトコピーする。
static_assert(detail::AttributeValue<Vec2> && detail::AttributeValue<Vec3> &&
              detail::AttributeValue<Vec4>);
static_assert(sizeof(Vec2) == 2 * sizeof(float) &&
              sizeof(Vec3) == 3 * sizeof(float) &&
              sizeof(Vec4) == 4 * sizeof(float));
static_assert(alignof(Vec2) == alignof(float) &&
              alignof(Vec3) == alignof(float) &&
              alignof(Vec4) == alignof(float));

/// @brief ピクセル入力属性の補間方式。
enum class Interpolation : uint8_t
{
  Perspective,    ///< 透視補正付き補間。
  NoPerspective,  ///< 画面空間での線形補間。
  Flat            ///< 第1頂点の値を使用。
};
using enum Interpolation;

/// @brief PS入力でのみ指定する、補間値と画面1ピクセル当たりの局所微分。
/// @note VSは同名のTを出力する。dxは右、dyは下方向。Flatでは両微分がT{}。
template <class T>
struct Gradient
{
  T value, dx, dy;
};

/// @brief 属性のメタデータを保持する非所有SoAビュー。
using Stream = detail::Stream;
/// @brief 頂点属性とインデックスを参照する非所有メッシュ。
/// @note 頂点・インデックス・属性配列の実体はDraw完了まで保持する。
struct Mesh
{
  std::span<const Stream> attributes;  ///< 頂点属性のSoAビュー。
  std::span<const uint16_t> indices;   ///< 三角形のインデックス列。
  size_t vertexCount;                  ///< 頂点数。
};

/// @brief 行優先の非所有バッファビュー。実体はDraw完了まで保持する。
template <class Pixel>
struct BufferView
{
  std::span<Pixel> pixels;  ///< 左上の要素から参照できる領域。
  int width;                ///< ビューの幅。
  int height;               ///< ビューの高さ。
  size_t stride;            ///< 行先頭間の要素数。バイト数ではない。
};

template <class Pixel, size_t N>
BufferView(std::span<Pixel, N>, int, int, size_t) -> BufferView<Pixel>;
template <class Pixel, size_t N>
BufferView(std::array<Pixel, N>&, int, int, size_t) -> BufferView<Pixel>;
template <class Pixel, size_t N>
BufferView(Pixel (&)[N], int, int, size_t) -> BufferView<Pixel>;

/// @brief カラーターゲット内の座標変換先。左上と寸法を画素単位で指定する。
/// @note
/// ターゲットをはみ出す場合も座標変換は変わらず、書き込み範囲だけが狭まる。
struct Viewport
{
  int x, y, width, height;
};

/// @brief ビューポートと書き込み先の共通範囲。[x0,x1) × [y0,y1)。
using RasterBounds = detail::RasterBounds;

namespace detail
{
template <class In>
struct PixelVaryings;
}

/// @brief 深度クリップ・投影後の三角形。各参照はコールバック中のみ有効。
template <class In>
struct ScreenTriangle
{
  using Values = typename detail::PixelVaryings<In>::Type;
  const std::array<Vec2, 3>& screen;
  const std::array<float, 3>& invW;
  const std::array<float, 3>& ndcZ;
  const std::array<Values, 3>& values;  ///< 勾配ではなく各頂点の属性値。

  /// @brief 任意の補助機能。被覆した各行を (y, left, rightExclusive)
  /// で通知する。
  template <class Span>
  void ForEachSpan(RasterBounds bounds, Span&& span) const;

  /// @brief
  /// 画素中心の入力・勾配を返す関数を作る。必要なら三角形ごとに一度呼ぶ。
  auto MakeInterpolator() const;
};

/// @brief
/// 独自ラスタライザー用の借用ビュー。範囲・深度状態の適用と格納は利用側が担う。
template <class Pixel, class U>
struct RasterContext
{
  BufferView<Pixel> target;
  const DepthBufferView* depth;
  RasterBounds bounds;
  DepthState depthState;
  const U& uniform;
};

namespace detail
{
/// @brief ターゲットの型を描画カーネル境界で消去する。
template <class Pixel>
RenderTarget EraseTarget(BufferView<Pixel> target)
{
  return {target.pixels.data(), target.pixels.size(), target.width,
          target.height, target.stride};
}
}  // namespace detail

/// @brief Uniformを束縛した頂点シェーダー。
/// @note Uniformの実体はDraw完了まで保持する。
using BoundVertexShader = detail::BoundShader<detail::VertexDesc>;
/// @brief Uniformを束縛したラスタ段（標準PSまたは独自の三角形処理）。
/// @note Uniformの実体はDraw完了まで保持する。
template <class Pixel>
using BoundPixelShader = detail::BoundShader<detail::PixelDesc, Pixel>;

/// @brief 属性配列から非所有のSoAビューを生成する。
/// @tparam T 属性の型。
/// @tparam N 属性の要素数。
/// @param name 属性名。
/// @param data 頂点ごとの属性配列。
/// @return 元の配列を参照するストリーム。
template <detail::AttributeValue T, size_t N>
Stream SoA(std::string_view name, const T (&data)[N]);

/// @brief 頂点シェーダーの記述子と専用カーネルを生成する。
/// @tparam Main 頂点シェーダー関数。
/// @return Uniformを束縛可能な頂点シェーダー。
template <auto Main>
constexpr auto MakeVertexShader();
/// @brief ピクセルシェーダーの記述子と専用カーネルを生成する。
/// @tparam Main ピクセルシェーダー関数。
/// @return Uniformを束縛可能なピクセルシェーダー。
/// @note std::optional<Pixel>の空値は色と深度を書かずに破棄する。
template <auto Main>
constexpr auto MakePixelShader();

/// @brief 画素シェーダーに代えて、三角形ごとの独自処理を登録する。
/// @note void(const ScreenTriangle<In>&, const RasterContext<Pixel, U>&)。
template <auto Main>
constexpr auto MakeTriangleRasterizer();

/// @brief 描画の結果。実行時に例外を生成しない。
enum class DrawResult : uint8_t
{
  Success,
  InvalidMesh,
  InvalidAttribute,
  InsufficientWorkspace,
  InvalidTarget,
  InvalidViewport,
  InvalidDepthState
};

/// @brief 直近のDrawの頂点キャッシュ統計。
struct VertexCacheStats
{
  size_t hits = 0;
  size_t misses = 0;
};

/// @brief ユーザー提供領域を使う非所有の描画コンテキスト。
struct RenderContext
{
  std::span<std::byte> workspace;
  VertexCacheStats cacheStats{};
  size_t peakBytes = 0;
};

/// @brief 呼び出し側が固定容量で確保する作業領域。
template <size_t Bytes, size_t Alignment>
struct RenderStorage
{
  alignas(Alignment) std::array<std::byte, Bytes> bytes;

  RenderContext Context() &
  {
    return {bytes};
  }
};

class Pipeline;
class MeshBinding;

namespace detail
{
/// @brief ユーザー定義の画素型に依存しない描画の準備と投入。
struct DrawAccess
{
  static DrawResult Prepare(Pipeline&, BoundVertexShader,
                            BoundShader<PixelDesc>);
  static DrawResult Execute(RenderContext&, const Pipeline&, const MeshBinding&,
                            BoundVertexShader, BoundShader<PixelDesc>,
                            const RenderTarget&, const DepthBufferView*,
                            const std::optional<Viewport>&, DepthState);
};
}  // namespace detail

/// @brief 頂点・ラスタ段のリンク結果。MeshやUniformは保持しない。
class Pipeline
{
 public:
  static constexpr size_t MaxAttributes = 16;
  static constexpr size_t CacheSize = 64;

  /// @brief 必要なキャッシュと三角形一時領域のバイト数。
  size_t RequiredBytes() const
  {
    return requiredBytes_;
  }

 private:
  friend DrawResult BindMesh(MeshBinding&, const Pipeline&, const Mesh&);
  friend struct detail::DrawAccess;

  detail::VertexDesc vertex_{};
  detail::PixelDesc pixel_{};
  std::array<size_t, MaxAttributes> offsets_{};
  std::array<size_t, MaxAttributes> slots_{};
  size_t position_ = 0;
  size_t requiredBytes_ = 0;
  bool ready_ = false;
};

/// @brief MeshのIndexと頂点入力を参照する。配列の寿命は呼び出し側で管理する。
/// @note Indexや属性構成の変更後はBindMeshをやり直す。
class MeshBinding
{
 private:
  friend DrawResult BindMesh(MeshBinding&, const Pipeline&, const Mesh&);
  friend struct detail::DrawAccess;

  std::span<const uint16_t> indices_;
  std::span<const detail::AttributeDesc> vertexInputs_;
  std::array<Stream, Pipeline::MaxAttributes> input_{};
  bool ready_ = false;
};

/// @brief シェーダー間の属性をリンクして必要な作業領域を計算する。
template <class Pixel>
DrawResult PreparePipeline(Pipeline& pipeline, BoundVertexShader vs,
                           BoundPixelShader<Pixel> ps)
{
  return detail::DrawAccess::Prepare(pipeline, vs, {ps.shader, ps.uniform});
}

/// @brief Indexと頂点入力を検証し、Pipelineで使えるMeshBindingを作る。
DrawResult BindMesh(MeshBinding& binding, const Pipeline& pipeline,
                    const Mesh& mesh);

/// @brief 事前リンク済みのMeshを描画する。クリアは行わない。
/// @note PSはカラー要素型そのもの、またはそのstd::optionalを返す。
/// @note 深度は同じ幅と高さのD16。depthがnullptrなら深度テストなし。
/// @note ビューポート省略時はビュー全体を使う。
/// @note 深度状態省略時はLESSで比較し、通過した深度を書き込む。
template <class Pixel>
DrawResult Draw(RenderContext& context, const Pipeline& pipeline,
                const MeshBinding& binding, BoundVertexShader vs,
                BoundPixelShader<Pixel> ps, BufferView<Pixel> target,
                const DepthBufferView* depth = nullptr,
                const std::optional<Viewport>& viewport = std::nullopt,
                DepthState depthState = {})
{
  return detail::DrawAccess::Execute(
      context, pipeline, binding, vs, {ps.shader, ps.uniform},
      detail::EraseTarget(target), depth, viewport, depthState);
}

}  // namespace usoralis

// ユーザー定義型でインスタンス化するテンプレートの実装。
#include "detail/Shader.inl"
