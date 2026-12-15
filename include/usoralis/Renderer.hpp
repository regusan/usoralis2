#pragma once

// uSoralis2の描画API。
#include <array>
#include <cstddef>
#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <span>
#include <string_view>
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

/// @brief RGB888の出力色。
struct Color
{
  uint8_t r, g, b;
};

/// @brief RGB565のネイティブ画素。シェーダーのRGB888から書き込み時に変換する。
struct Rgb565
{
  uint16_t value = 0;

  constexpr Rgb565() = default;
  constexpr Rgb565(uint8_t r, uint8_t g, uint8_t b)
      : value(static_cast<uint16_t>(((r & 0xf8u) << 8) | ((g & 0xfcu) << 3) |
                                    (b >> 3)))
  {
  }
  constexpr Rgb565(Color color) : Rgb565(color.r, color.g, color.b)
  {
  }
};
static_assert(sizeof(Rgb565) == 2);
static_assert(Rgb565{255, 0, 0}.value == 0xf800);
static_assert(Rgb565{0, 255, 0}.value == 0x07e0);
static_assert(Rgb565{0, 0, 255}.value == 0x001f);
static_assert(Rgb565{255, 255, 255}.value == 0xffff);

/// @brief ビルドターゲットで解像度と画素形式を固定した非所有の描画先。
struct FramebufferView
{
#if defined(USORALIS_FRAMEBUFFER_WIDTH)
  static constexpr int Width = USORALIS_FRAMEBUFFER_WIDTH;
#else
  static constexpr int Width = 320;
#endif
  static constexpr int Height = 240;
  static constexpr size_t PixelCount = Width * Height;
#if defined(USORALIS_FRAMEBUFFER_RGB565)
  using Pixel = Rgb565;
#else
  using Pixel = Color;
#endif
  std::span<Pixel, PixelCount> pixels;
};

/// @brief 固定解像度の非所有D16_UNORMバッファ。クリアは呼び出し側で行う。
struct DepthBufferView
{
  std::span<uint16_t, FramebufferView::PixelCount> values;
};

/// @brief Uniformを束縛した頂点シェーダー。
/// @note Uniformの実体はDraw完了まで保持する。
using BoundVertexShader = detail::BoundShader<detail::VertexDesc>;
/// @brief Uniformを束縛したピクセルシェーダー。
/// @note Uniformの実体はDraw完了まで保持する。
using BoundPixelShader = detail::BoundShader<detail::PixelDesc>;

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
template <auto Main>
constexpr auto MakePixelShader();

/// @brief 描画の結果。実行時に例外を生成しない。
enum class DrawResult : uint8_t
{
  Success,
  InvalidMesh,
  InvalidAttribute,
  InsufficientWorkspace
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

class MeshBinding;

/// @brief 頂点・ピクセルシェーダー間のリンク結果。MeshやUniformは保持しない。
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
  friend DrawResult PreparePipeline(Pipeline&, BoundVertexShader,
                                    BoundPixelShader);
  friend DrawResult BindMesh(MeshBinding&, const Pipeline&, const Mesh&);
  friend DrawResult Draw(RenderContext&, const Pipeline&, const MeshBinding&,
                         BoundVertexShader, BoundPixelShader, FramebufferView,
                         const DepthBufferView*);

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
  friend DrawResult Draw(RenderContext&, const Pipeline&, const MeshBinding&,
                         BoundVertexShader, BoundPixelShader, FramebufferView,
                         const DepthBufferView*);

  std::span<const uint16_t> indices_;
  std::span<const detail::AttributeDesc> vertexInputs_;
  std::array<Stream, Pipeline::MaxAttributes> input_{};
  bool ready_ = false;
};

/// @brief シェーダー間の属性をリンクして必要な作業領域を計算する。
DrawResult PreparePipeline(Pipeline& pipeline, BoundVertexShader vs,
                           BoundPixelShader ps);

/// @brief Indexと頂点入力を検証し、Pipelineで使えるMeshBindingを作る。
DrawResult BindMesh(MeshBinding& binding, const Pipeline& pipeline,
                    const Mesh& mesh);

/// @brief 事前リンク済みのMeshを描画する。ターゲットのクリアは行わない。
/// @note UniformはDrawごとに差し替え可能。depthがnullptrなら深度テストなし。
DrawResult Draw(RenderContext& context, const Pipeline& pipeline,
                const MeshBinding& binding, BoundVertexShader vs,
                BoundPixelShader ps, FramebufferView target,
                const DepthBufferView* depth = nullptr);

}  // namespace usoralis

// ユーザー定義型でインスタンス化するテンプレートの実装。
#include "detail/Shader.inl"
