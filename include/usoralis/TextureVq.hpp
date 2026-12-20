#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace usoralis
{

/// @brief 2×2の左上、右上、左下、右下に対応するパターン。
template <class Texel>
using VqBlock = std::array<Texel, 4>;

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
    const auto columns = width / 2 + width % 2;
    const auto rows = height / 2 + height % 2;
    if (blockIds.size() / columns != rows || blockIds.size() % columns != 0)
    {
      return std::nullopt;
    }
    if (dictionary.size() < 256)
    {
      for (const auto id : blockIds)
      {
        if (id >= dictionary.size())
        {
          return std::nullopt;
        }
      }
    }
    return VqTextureView{columns, blockIds.data(), dictionary.data()};
  }

  /// @brief 有効範囲内の整数座標のテクセルを取得する。UV変換や境界処理は呼出側で行う。
  [[nodiscard]] constexpr Texel Fetch(std::size_t x, std::size_t y) const
  {
    const auto id = ids_[(y / 2) * columns_ + x / 2];
    return dictionary_[id][(y % 2) * 2 + x % 2];
  }

 private:
  constexpr VqTextureView(std::size_t columns, const std::uint8_t* ids,
                          const VqBlock<Texel>* dictionary)
      : columns_(columns), ids_(ids), dictionary_(dictionary)
  {
  }

  std::size_t columns_;
  const std::uint8_t* ids_;
  const VqBlock<Texel>* dictionary_;
};

/// @brief 各パターン内の4色番号をパレットから解決する。失敗時は出力を変更しない。
/// @note 入出力は重ねないこと。成功時は先頭のindexed.size()要素だけを書き換える。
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
      for (const auto index : block)
      {
        if (index >= palette.size())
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
