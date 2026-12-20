#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>

namespace usoralis
{

/// @brief 2×2の左上、右上、左下、右下に対応するパターン。
template <class Texel>
using VqBlock = std::array<Texel, 4>;

/// @brief 画面で1画素進んだときの正規化UVの差。
struct VqUvStep
{
  float u, v;
};

template <class Texel>
class VqMipTextureView;

/// @brief 8ビットのブロックIDと展開済み辞書を借用する読み取り専用ビュー。
template <class Texel>
class VqTextureView
{
 public:
  /// @brief ID面の寸法と全IDをロード時に検査する。失敗時は空を返す。
  /// @note 両配列はビューより長く生存させ、使用中は変更しないこと。
  [[nodiscard]] static constexpr std::optional<VqTextureView> Create(
      std::size_t width, std::size_t height,
      std::span<const std::uint8_t> blockIds,
      std::span<const VqBlock<Texel>> dictionary)
  {
    if (width == 0 || height == 0 || dictionary.empty() ||
        dictionary.size() > 256)
    {
      return std::nullopt;
    }
    const auto Columns = width / 2 + width % 2;
    const auto Rows = height / 2 + height % 2;
    if (blockIds.size() / Columns != Rows || blockIds.size() % Columns != 0)
    {
      return std::nullopt;
    }
    if (dictionary.size() < 256)
    {
      for (const auto Id : blockIds)
      {
        if (Id >= dictionary.size())
        {
          return std::nullopt;
        }
      }
    }
    return VqTextureView{Columns, blockIds.data(), dictionary.data()};
  }

  /// @brief
  /// 有効範囲内の整数座標のテクセルを取得する。UV変換や境界処理は呼出側で行う。
  [[nodiscard]] constexpr Texel Fetch(std::size_t x, std::size_t y) const
  {
    const auto Id = ids_[(y / 2) * columns_ + x / 2];
    return dictionary_[Id][(y % 2) * 2 + x % 2];
  }

 private:
  friend class VqMipTextureView<Texel>;

  constexpr VqTextureView(std::size_t columns, const std::uint8_t* ids,
                          const VqBlock<Texel>* dictionary)
      : columns_(columns), ids_(ids), dictionary_(dictionary)
  {
  }

  std::size_t columns_;
  const std::uint8_t* ids_;
  const VqBlock<Texel>* dictionary_;
};

/// @brief 詰めたID面と、全ミップで共通の展開済みVQ辞書を借用する。
template <class Texel>
class VqMipTextureView
{
 public:
  using BlockIds = std::span<const std::uint8_t>;

  /// @brief 選んだ1レベルの寸法と整数座標で参照するビュー。
  struct LevelView
  {
    std::size_t width, height;
    VqTextureView<Texel> texture;
  };

  /// @brief レベル0から連続するミップを検査し、入力をコピーせずに参照する。
  /// @note 次の寸法は各軸の max(1, 寸法 / 2)。途中で終えてもよい。
  /// @note 各段のID面に行パディングはない。段同士は離して配置してよい。
  /// @note レベル表、各ID面、辞書はビューより長く生存させ、使用中は変更しない。
  [[nodiscard]] static constexpr std::optional<VqMipTextureView> Create(
      std::size_t baseWidth, std::size_t baseHeight,
      std::span<const BlockIds> levels,
      std::span<const VqBlock<Texel>> dictionary)
  {
    if (baseWidth == 0 || baseHeight == 0 || levels.empty() ||
        levels.size() > static_cast<std::size_t>(
                            std::bit_width(std::max(baseWidth, baseHeight))))
    {
      return std::nullopt;
    }
    for (std::size_t i = 0; i < levels.size(); ++i)
    {
      if (!VqTextureView<Texel>::Create(MipSide(baseWidth, i),
                                        MipSide(baseHeight, i), levels[i],
                                        dictionary))
      {
        return std::nullopt;
      }
    }
    return VqMipTextureView{baseWidth, baseHeight, levels, dictionary.data()};
  }

  /// @brief ロード済みのレベル数を返す。
  [[nodiscard]] constexpr std::size_t LevelCount() const
  {
    return levels_.size();
  }

  /// @brief 描画側が指定したレベルの寸法とビューを返す。範囲外は空。
  /// @note IDの再検査、辞書の展開、ピクセルごとの寸法計算はしない。
  [[nodiscard]] constexpr std::optional<LevelView> Level(std::size_t lod) const
  {
    if (lod >= levels_.size())
    {
      return std::nullopt;
    }
    const auto Width = MipSide(baseWidth_, lod);
    const auto Height = MipSide(baseHeight_, lod);
    const auto Columns = Width / 2 + Width % 2;
    return LevelView{
        Width, Height,
        VqTextureView<Texel>{Columns, levels_[lod].data(), dictionary_}};
  }

  /// @brief 右と下へのUV差から等方的な最近接ミップ番号を求める。
  /// @note 元画像のテクセル単位で長い方の差を使い、同距離なら粗い方を選ぶ。
  /// @note NaNがあれば0、NaNがなく無限大があれば最後のレベルを返す。
  [[nodiscard]] constexpr std::size_t SelectLevel(VqUvStep dx,
                                                  VqUvStep dy) const
  {
    if (levels_.size() == 1 || IsNan(dx.u) || IsNan(dx.v) || IsNan(dy.u) ||
        IsNan(dy.v))
    {
      return 0;
    }
    const auto Last = levels_.size() - 1;
    return ClosestLevel(std::max(SquaredTexelStep(dx), SquaredTexelStep(dy)),
                        Last);
  }

 private:
  /// @brief 指定可能なlodはCreateで整数幅以下に制限している。
  static constexpr std::size_t MipSide(std::size_t base, std::size_t lod)
  {
    return std::max<std::size_t>(1, base >> lod);
  }

  template <class Float>
  static constexpr bool Binary32 = sizeof(Float) == sizeof(std::uint32_t) &&
                                   std::numeric_limits<Float>::is_iec559 &&
                                   std::numeric_limits<Float>::digits == 24;

  /// @brief binary32では最適化設定にかかわらずNaNを区別する。
  template <class Float>
  static constexpr bool IsNan(Float value)
  {
    if constexpr (Binary32<Float>)
    {
      return (std::bit_cast<std::uint32_t>(value) & 0x7fffffffu) > 0x7f800000u;
    }
    else
    {
      return value != value;
    }
  }

  /// @brief 極端な入力でも平方をあふれさせない。
  constexpr float SquaredTexelStep(VqUvStep step) const
  {
    // 64ビット以下の寸法では、この距離ですでに最後の段に達する。
    static_assert(std::numeric_limits<std::size_t>::digits <= 64);
    constexpr float Cap = 0x1p+63f;
    const auto Magnitude = [](float n)
    {
      return n < 0.0f ? -n : n;
    };
    const float u =
        std::min(Magnitude(step.u), Cap) * static_cast<float>(baseWidth_);
    const float v =
        std::min(Magnitude(step.v), Cap) * static_cast<float>(baseHeight_);
    return u >= Cap || v >= Cap ? Cap * Cap : u * u + v * v;
  }

  /// @brief rho² = 2, 8, 32, ... が、LODを一つ粗くする境界。
  template <class Float>
  static constexpr std::size_t ClosestLevel(Float squared, std::size_t last)
  {
    if (squared < 2)
    {
      return 0;
    }
    if constexpr (Binary32<Float>)
    {
      const auto Exponent =
          (std::bit_cast<std::uint32_t>(squared) >> 23) & 255u;
      return std::min(last, static_cast<std::size_t>((Exponent - 126u) / 2u));
    }
    else
    {
      std::size_t lod = 0;
      for (Float boundary = 2; lod < last && squared >= boundary; boundary *= 4)
      {
        ++lod;
      }
      return lod;
    }
  }

  constexpr VqMipTextureView(std::size_t baseWidth, std::size_t baseHeight,
                             std::span<const BlockIds> levels,
                             const VqBlock<Texel>* dictionary)
      : baseWidth_(baseWidth),
        baseHeight_(baseHeight),
        levels_(levels),
        dictionary_(dictionary)
  {
  }

  std::size_t baseWidth_, baseHeight_;
  std::span<const BlockIds> levels_;
  const VqBlock<Texel>* dictionary_;
};

/// @brief
/// 各パターン内の4色番号をパレットから解決する。失敗時は出力を変更しない。
/// @note
/// 入出力は重ねないこと。成功時は先頭のindexed.size()要素だけを書き換える。
template <class Texel>
[[nodiscard]] constexpr bool ExpandVqDictionary(
    std::span<const VqBlock<std::uint8_t>> indexed,
    std::span<const Texel> palette, std::span<VqBlock<Texel>> output)
{
  if (indexed.empty() || indexed.size() > 256 || palette.empty() ||
      palette.size() > 256 || output.size() < indexed.size())
  {
    return false;
  }
  if (palette.size() < 256)
  {
    for (const auto& block : indexed)
    {
      for (const auto Index : block)
      {
        if (Index >= palette.size())
        {
          return false;
        }
      }
    }
  }
  for (std::size_t i = 0; i < indexed.size(); ++i)
  {
    for (std::size_t j = 0; j < 4; ++j)
    {
      output[i][j] = palette[indexed[i][j]];
    }
  }
  return true;
}

}  // namespace usoralis
