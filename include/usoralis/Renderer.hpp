#pragma once

// uSoralis2の描画API。
#include <array>
#include <cstddef>
#include <cstdint>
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

/// @brief 2成分の浮動小数点ベクトル。
struct Vec2
{
  float x, y;
};
/// @brief 4成分の浮動小数点ベクトル。
struct Vec4
{
  float x, y, z, w;
};
/// @brief ベクトルを成分ごとに加算する。
/// @param a 左辺。
/// @param b 右辺。
/// @return 加算結果。
inline Vec2 operator+(Vec2 a, Vec2 b)
{
  return {a.x + b.x, a.y + b.y};
}
/// @brief ベクトルの各成分にスカラーを乗算する。
/// @param a ベクトル。
/// @param b スカラー。
/// @return 乗算結果。
inline Vec2 operator*(Vec2 a, float b)
{
  return {a.x * b, a.y * b};
}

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

/// @brief 固定解像度のフレームバッファ。
struct Framebuffer
{
  // ビルドターゲットごとに解像度を統一する。
#if defined(USORALIS_FRAMEBUFFER_WIDTH)
  static constexpr int Width = USORALIS_FRAMEBUFFER_WIDTH;
#else
  static constexpr int Width = 320;
#endif
  static constexpr int Height = 240;
#if defined(USORALIS_FRAMEBUFFER_RGB565)
  using Pixel = Rgb565;
#else
  using Pixel = Color;
#endif
  std::array<Pixel, Width * Height> pixels{};
};

/// @brief 共有可能なD16_UNORM深度バッファ。フレーム開始時にClearする。
struct DepthBuffer
{
  std::array<uint16_t, Framebuffer::Width * Framebuffer::Height> values;

  /// @brief 遠面の深度で初期化する。
  void Clear()
  {
    values.fill(0xffffu);
  }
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

/// @brief Meshとシェーダーのリンク結果。頂点・Indexの実体は外部で保持する。
/// @note 構築後にMeshのIndexや属性の構成を変更した場合は再構築する。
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
  friend DrawResult PreparePipeline(Pipeline&, const Mesh&, BoundVertexShader,
                                    BoundPixelShader);
  friend DrawResult Draw(RenderContext&, const Pipeline&, BoundVertexShader,
                          BoundPixelShader, Framebuffer&, DepthBuffer*);

  std::span<const uint16_t> indices_;
  detail::VertexDesc vertex_{};
  detail::PixelDesc pixel_{};
  std::array<Stream, MaxAttributes> input_{};
  std::array<size_t, MaxAttributes> offsets_{};
  std::array<size_t, MaxAttributes> slots_{};
  size_t position_ = 0;
  size_t requiredBytes_ = 0;
  bool ready_ = false;
};

/// @brief Indexの検証と属性リンクを事前に行う。動的確保は行わない。
DrawResult PreparePipeline(Pipeline& pipeline, const Mesh& mesh,
                           BoundVertexShader vs, BoundPixelShader ps);

/// @brief 事前リンク済みのMeshを描画する。UniformはDrawごとに変更可能。
DrawResult Draw(RenderContext& context, const Pipeline& pipeline,
                BoundVertexShader vs, BoundPixelShader ps, Framebuffer& target,
                DepthBuffer* depth = nullptr);

/// @brief 固定容量の頂点キャッシュを使って三角形ごとに描画する。
DrawResult Draw(RenderContext& context, const Mesh& mesh, BoundVertexShader vs,
                BoundPixelShader ps, Framebuffer& target,
                DepthBuffer* depth = nullptr);

/// @brief 互換用の固定作業領域を使って描画する。並列実行不可。
/// @param mesh 描画対象のメッシュ。
/// @param vs Uniformを束縛済みの頂点シェーダー。
/// @param ps Uniformを束縛済みのピクセルシェーダー。
/// @param target 描画先。
/// @param depth 深度バッファ。nullptrなら深度テストを無効にする。
/// @return 描画の結果。
DrawResult Draw(const Mesh& mesh, BoundVertexShader vs, BoundPixelShader ps,
                Framebuffer& target, DepthBuffer* depth = nullptr);

}  // namespace usoralis

// ユーザー定義型でインスタンス化するテンプレートの実装。
#include "detail/Shader.inl"
