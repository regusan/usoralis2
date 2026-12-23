#pragma once

// テンプレート実装専用。公開ヘッダの末尾から取り込む。
#include <algorithm>
#include <cmath>
#include <concepts>
#include <cstring>
#if !defined(USORALIS_STATIC_ANALYSIS)
#include <meta>
#include <ranges>
#include <vector>
#endif
#include <utility>

namespace usoralis::detail
{

#if defined(USORALIS_STATIC_ANALYSIS)
/// @brief 静的解析時はリフレクションによるメンバー展開を省略する。
/// @note 実行用のシェーダーを生成するための実装ではない。
template <class T, class F>
constexpr void Fields(F)
{
}
#else

// 未指定の属性はPerspectiveとして扱う。
// clang-format off
// 旧世代のフォーマッタがC++26リフレクション構文を分割しないようにする。
/// @brief 属性に指定された補間方式を取得する。
template <std::meta::info M>
consteval Interpolation GetMode()
{
  static_assert(
      std::meta::annotations_of_with_type(M, ^^Interpolation).size() <= 1,
      "Multiple interpolation annotations");
  auto annotations = std::meta::annotations_of_with_type(M, ^^Interpolation);
  return annotations.empty()
             ? Perspective
             : std::meta::extract<Interpolation>(
                   std::meta::constant_of(annotations.front()));
}

// 各メンバーの処理を静的に展開し、名前と補間方式を渡す。
/// @brief 構造体の非静的データメンバーをコンパイル時に列挙する。
template <class T, class F>
constexpr void Fields(F f)
{
  template for (constexpr auto Member : std::define_static_array(
      std::meta::nonstatic_data_members_of(
          ^^T, std::meta::access_context::current())))
  {
    f.template operator()<&[:Member:], GetMode<Member>()>(
        std::meta::identifier_of(Member));
  }
}
// clang-format on
#endif

/// @brief メンバーポインタMが指すデータ型（参照・cv修飾を除く）。
template <class T, auto M>
using MemberType = std::remove_cvref_t<decltype(std::declval<T&>().*M)>;

template <class T>
struct VaryingType
{
  using Type = T;
  static constexpr bool HasGradient = false;
};

template <class T>
struct VaryingType<Gradient<T>>
{
  using Type = T;
  static constexpr bool HasGradient = true;
};

// Gradientを使わない場合は元の型のまま。使う場合のみ、値だけを運ぶ型を生成する。
// これにより頂点キャッシュだけでなくクリップ、属性平面、スパンの一時値もTの幅。
#if !defined(USORALIS_STATIC_ANALYSIS)
// clang-format off
template <class In>
struct PixelVaryings
{
  struct Compact;
  static constexpr bool HasGradient = []
  {
    bool result = false;
    Fields<In>([&]<auto M, Interpolation>(std::string_view)
    {
      result |= VaryingType<MemberType<In, M>>::HasGradient;
    });
    return result;
  }();
  consteval
  {
    if constexpr (HasGradient)
    {
      std::vector<std::meta::info> fields;
      Fields<In>([&]<auto M, Interpolation Mode>(std::string_view name)
      {
        using T = typename VaryingType<MemberType<In, M>>::Type;
        fields.push_back(std::meta::data_member_spec(^^T, {
            .name = name, .annotations = {std::meta::reflect_constant(Mode)}}));
      });
      std::meta::define_aggregate(^^Compact, fields);
    }
  }
  using Type = std::conditional_t<HasGradient, Compact, In>;
};

/// @brief 同じ宣言順で生成したRawのフィールドとPS入力のフィールドを対応させる。
template <class In, class Raw, class F>
constexpr void PairedFields(F f)
{
  constexpr auto Members = std::define_static_array(std::meta::nonstatic_data_members_of(
      ^^In, std::meta::access_context::current()));
  constexpr auto RawMembers = std::define_static_array(std::meta::nonstatic_data_members_of(
      ^^Raw, std::meta::access_context::current()));
  template for (constexpr auto I : std::views::iota(size_t{0}, Members.size()))
  {
    constexpr auto M = Members[I], R = RawMembers[I];
    f.template operator()<&[:M:], &[:R:], GetMode<M>()>();
  }
}
// clang-format on
#else
template <class In>
struct PixelVaryings
{
  using Type = In;
};
template <class In, class Raw, class F>
constexpr void PairedFields(F)
{
}
#endif

// 属性名を32bit FNV-1aで識別する。衝突対策として照合時は名前も比較する。
/// @brief 属性名の32bit FNV-1aハッシュを求める。
constexpr uint32_t Hash(std::string_view s)
{
  uint32_t h = 2166136261u;  // FNV-1a
  for (unsigned char c : s)
  {
    h = (h ^ c) * 16777619u;
  }
  return h;
}

/// @brief 属性名と型から属性記述子を生成する。
template <AttributeValue T>
constexpr AttributeDesc DescribeField(std::string_view name)
{
  static_assert(!VaryingType<T>::HasGradient,
                "Gradient<T> belongs on a pixel input only");
  return {name, Hash(name), TypeOf<T>(), sizeof(T), alignof(T)};
}

// 構造体Tの全属性をコンパイル時に記述子の配列に変換する。
// 1回目の列挙で要素数を求め、2回目で各記述子を埋める。
/// @brief 構造体の全属性の記述子を生成する。
template <class T>
consteval auto Describe()
{
  constexpr auto Count = []
  {
    size_t n = 0;
    Fields<T>(
        [&]<auto, Interpolation>(std::string_view)
        {
          ++n;
        });
    return n;
  }();
  std::array<AttributeDesc, Count> result{};
  size_t i = 0;
  Fields<T>(
      [&]<auto M, Interpolation>(std::string_view name)
      {
        result[i++] = DescribeField<MemberType<T, M>>(name);
      });
  return result;
}
/// @brief 型ごとの静的な属性記述子配列。
template <class T>
inline constexpr auto Attributes = Describe<T>();

// 照合済みのストリームから頂点iの値を取得する。memcpyで型の別名参照を避ける。
/// @brief SoAストリームから指定要素を読み出す。
template <AttributeValue T>
T Load(const Stream& s, size_t i)
{
  T value;
  // SoAは密に格納されるため、要素間隔はコンパイル時定数。
  // 中間バイトバッファも同じ方法で安全に読み出せる。
  std::memcpy(&value, s.data + i * sizeof(T), sizeof(T));
  return value;
}

// 照合済みのSoAから必要な値だけを取り出し、シェーダー入力Tを1頂点分構築する。
/// @brief 照合済み属性から1頂点分の入力を構築する。
template <class T>
T Gather(std::span<const Stream> streams, size_t vertex)
{
  T value{};
  size_t i = 0;
  // メンバーごとに静的展開。HASH検索は行わない。
  Fields<T>(
      [&]<auto M, Interpolation>(std::string_view)
      {
        value.*M = Load<MemberType<T, M>>(streams[i++], vertex);
      });
  return value;
}

/// @brief ユーザー関数のシグネチャから入力・出力・Uniform型を取得する。
/// @note R(const I&, const U&) の形式の関数のみ対応する。
template <class>
struct Signature;
template <class R, class I, class U>
struct Signature<R (*)(const I&, const U&)>
{
  static constexpr bool IsTriangle = false;
  using Out = R;
  using In = I;
  using Uniform = U;
};

/// @brief 三角形コールバックから必要な属性・画素・Uniformを取得する。
template <class I, class P, class U>
struct Signature<void (*)(const ScreenTriangle<I>&, const RasterContext<P, U>&)>
{
  static constexpr bool IsTriangle = true;
  using In = I;
  using Pixel = P;
  using Uniform = U;
};

// VSごとに1つ生成される頂点処理ループ。Mesh型・PS型に依存しない。
// Mainは非型テンプレート引数なので、呼び出し先がコンパイル時に確定する。
/// @brief 登録済み頂点シェーダーを指定範囲の頂点に適用する。
template <auto Main>
void VertexKernel(const VertexJob& job)
{
  using S = Signature<decltype(Main)>;
  using In = typename S::In;
  using Out = typename S::Out;
  const auto& uniform = *static_cast<const typename S::Uniform*>(job.uniform);
  for (size_t v = 0; v < job.count; ++v)
  {
    // 必要な属性からVertexInを構築してVSを実行する（インライン化可能）。
    Out out = Main(Gather<In>(job.input, job.first + v), uniform);
    // VertexOutをメンバーごとに分解し、必要な出力先にSoA形式で書き込む。
    size_t i = 0;
    Fields<Out>(
        [&]<auto M, Interpolation>(std::string_view)
        {
          // 未使用出力にはバッファを確保せず、書き込みもしない
          if (auto* dst = job.output[i++])
          {
            std::memcpy(dst + (job.outputFirst + v) * sizeof(out.*M), &(out.*M),
                        sizeof(out.*M));
          }
        });
  }
}

/// @brief 補間に必要な演算を持つ型。整数はFlatのみ許可。
template <class T>
concept Interpolatable = !std::is_integral_v<T> && !std::is_enum_v<T> &&
                         requires(T a, T b, T c, float w) {
                           { a * w + b * w + c * w } -> std::convertible_to<T>;
                         };

// PS入力Tの各属性を、三角形の3頂点の値と重心座標から補間する。
// linearは画面空間の重心座標、perspectiveは透視補正後の重心座標。
/// @brief 三角形の頂点属性を重心座標で補間する。
template <class T>
T Interpolate(const std::array<T, 3>& values, Vec4 linear, Vec4 perspective)
{
  T in{};
  Fields<T>(
      [&]<auto M, Interpolation Mode>(std::string_view)
      {
        // 補間方式はテンプレート引数。実行時のモード分岐は不要。
        if constexpr (Mode == Flat)
        {
          // 基準頂点（インデックス順の第1頂点）の値をそのまま渡す。
          in.*M = values[0].*M;
        }
        else
        {
          static_assert(Interpolatable<MemberType<T, M>>,
                        "Non-Flat varying must support weighted addition");
          // 属性に対応する重心座標を選び、3頂点の重み付き和を求める。
          const auto B = Mode == Perspective ? perspective : linear;
          in.*M = (values[0].*M) * B.x + (values[1].*M) * B.y +
                  (values[2].*M) * B.z;
        }
      });
  return in;
}

// PS入力にPerspective属性が存在するかをコンパイル時に判定する。
/// @brief 透視補正が必要な属性の有無を静的に判定する。
template <class T>
consteval bool HasPerspective()
{
  bool found = false;
  Fields<T>(
      [&]<auto, Interpolation Mode>(std::string_view)
      {
        found |= Mode == Perspective;
      });
  return found;
}

// 辺abと点pの符号付き外積（2倍の面積）。内外判定と重心座標に使用する。
/// @brief 辺と点がなす符号付き面積の2倍を求める。
inline float Edge(Vec2 a, Vec2 b, Vec2 p)
{
  return (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
}

/// @brief PSの戻り値から、格納する画素型と破棄の有無を取得する。
template <class R>
struct PixelOutput
{
  using Pixel = R;
  static constexpr bool MayDiscard = false;
};

template <class P>
struct PixelOutput<std::optional<P>>
{
  using Pixel = P;
  static constexpr bool MayDiscard = true;
};

// Scanline2専用のラスタカーネル。
#include "RasterScanline.inl"

}  // namespace usoralis::detail

namespace usoralis
{

// C++配列からSoAストリームを作る。頂点データ自体はコピーしない。
template <detail::AttributeValue T, size_t N>
Stream SoA(std::string_view name, const T (&data)[N])
{
  return {detail::DescribeField<T>(name), std::as_bytes(std::span{data}).data(),
          N};
}

// VSを登録: 入出力属性の静的記述子と専用カーネルへのポインタを束ねる。
template <auto Main>
constexpr auto MakeVertexShader()
{
  using S = detail::Signature<decltype(Main)>;
  return detail::Shader<detail::VertexDesc, typename S::Uniform>{
      {detail::Attributes<typename S::In>, detail::Attributes<typename S::Out>,
       &detail::VertexKernel<Main>}};
}
// PSを登録: 入力属性の静的記述子と専用ラスタカーネルへのポインタを束ねる。
template <auto Main>
constexpr auto MakePixelShader()
{
  using S = detail::Signature<decltype(Main)>;
  return detail::Shader<detail::PixelDesc, typename S::Uniform,
                        typename detail::PixelOutput<typename S::Out>::Pixel>{
      {detail::Attributes<typename detail::PixelVaryings<typename S::In>::Type>,
       &detail::RasterKernel<Main>}};
}

template <auto Main>
constexpr auto MakeTriangleRasterizer()
{
  using S = detail::Signature<decltype(Main)>;
  static_assert(S::IsTriangle,
                "Expected void(const ScreenTriangle<In>&, const "
                "RasterContext<Pixel, U>&)");
  return detail::Shader<detail::PixelDesc, typename S::Uniform,
                        typename S::Pixel>{
      {detail::Attributes<typename detail::PixelVaryings<typename S::In>::Type>,
       &detail::RasterDepthKernel<Main, true>}};
}

}  // namespace usoralis

#include "TriangleRasterizer.inl"
