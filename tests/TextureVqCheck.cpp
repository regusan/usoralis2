#include <usoralis/PixelFormats.hpp>
#include <usoralis/TextureVq.hpp>

#include <cstdlib>
#include <limits>

namespace
{
using namespace usoralis;
using Block = VqBlock<Rgb565>;
using View = VqTextureView<Rgb565>;

static_assert(sizeof(Block) == 8);

/// @brief 256個の直接色パターンを作り、奇数寸法の全画素を確認する。
bool CheckAllTexels()
{
  std::array<Block, 256> dictionary{};
  for (std::size_t i = 0; i < dictionary.size(); ++i)
  {
    for (std::size_t j = 0; j < 4; ++j)
    {
      dictionary[i][j].value =
          static_cast<std::uint16_t>(0xf800u ^ (i * 129u + j * 511u));
    }
  }
  // 31×31の画像は16×16ブロック。すべてのIDを非単調順で使用する。
  std::array<std::uint8_t, 256> ids{};
  for (std::size_t i = 0; i < ids.size(); ++i)
  {
    ids[i] = static_cast<std::uint8_t>(255u - 17u * i);
  }
  constexpr std::size_t Side = 31;
  const auto DirectView = View::Create(Side, Side, ids, dictionary);
  if (!DirectView)
  {
    return false;
  }
  for (std::size_t y = 0; y < Side; ++y)
  {
    for (std::size_t x = 0; x < Side; ++x)
    {
      const auto Id = ids[(y >> 1) * 16 + (x >> 1)];
      const auto Expected = dictionary[Id][(x & 1u) | ((y & 1u) << 1)].value;
      if (DirectView->Fetch(x, y).value != Expected)
      {
        return false;
      }
    }
  }
  return true;
}

/// @brief 最小形状、範囲外ID、容量不足と寸法のオーバーフローを検証する。
constexpr bool CheckBoundaries()
{
  constexpr Rgb565 Color{255, 0, 0};
  constexpr Block Dictionary[] = {{Color, Color, Color, Color}};
  constexpr auto Max = std::numeric_limits<std::size_t>::max();
  constexpr std::uint8_t Ids[] = {0, 0};
  constexpr std::uint8_t BadId[] = {1};
  const auto OneId = std::span(Ids).first(1);
  const auto Image = View::Create(1, 1, OneId, Dictionary);
  constexpr std::array<Block, 257> LargeDictionary{};
  return Image && Image->Fetch(0, 0).value == Color.value &&
         !View::Create(1, 1, BadId, Dictionary) &&
         !View::Create(1, 1, OneId, {}) &&
         !View::Create(1, 1, Ids, Dictionary) &&
         !View::Create(3, 2, OneId, Dictionary) &&
         !View::Create(0, 1, OneId, Dictionary) &&
         !View::Create(1, 0, OneId, Dictionary) &&
         !View::Create(Max, Max, OneId, Dictionary) &&
         !View::Create(1, 1, OneId, LargeDictionary);
}
static_assert(CheckBoundaries());
}  // namespace

/// @brief テクスチャ読出しの実行時検査。
int main()
{
  if (!CheckAllTexels())
  {
    return EXIT_FAILURE;
  }
}
