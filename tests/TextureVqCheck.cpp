#include <usoralis/PixelFormats.hpp>
#include <usoralis/TextureVq.hpp>

#include <cstdlib>
#include <limits>

namespace
{
using namespace usoralis;
using Block = VqBlock<Rgb565>;
using IndexBlock = VqBlock<std::uint8_t>;
using View = VqTextureView<Rgb565>;

static_assert(sizeof(Block) == 8);
static_assert(sizeof(IndexBlock) == 4);

/// @brief 256種類の色とパターンを区別し、奇数寸法の全画素を直接色と照合する。
bool CheckAllTexels()
{
  std::array<Rgb565, 256> colors{};
  std::array<IndexBlock, 256> indices{};
  std::array<Block, 256> direct{}, expanded{};
  for (std::size_t i = 0; i < colors.size(); ++i)
  {
    colors[i].value = static_cast<std::uint16_t>(0xf800u ^ (i * 129u));
  }
  for (std::size_t i = 0; i < direct.size(); ++i)
  {
    for (std::size_t j = 0; j < 4; ++j)
    {
      const auto K = static_cast<std::uint8_t>(i + j * 41u);
      indices[i][j] = K;
      direct[i][j] = colors[K];
    }
  }
  if (!ExpandVqDictionary<Rgb565>(indices, colors, expanded))
  {
    return false;
  }
  // 31×31の画像は16×16ブロック。すべてのIDを非単調順で使用する。
  std::array<std::uint8_t, 256> ids{};
  for (std::size_t i = 0; i < ids.size(); ++i)
  {
    ids[i] = static_cast<std::uint8_t>(255u - 17u * i);
  }
  constexpr std::size_t Side = 31;
  const auto DirectView = View::Create(Side, Side, ids, direct);
  const auto IndexedView = View::Create(Side, Side, ids, expanded);
  if (!DirectView || !IndexedView)
  {
    return false;
  }
  for (std::size_t y = 0; y < Side; ++y)
  {
    for (std::size_t x = 0; x < Side; ++x)
    {
      const auto Id = ids[(y >> 1) * 16 + (x >> 1)];
      const auto Expected = direct[Id][(x & 1u) | ((y & 1u) << 1)].value;
      if (DirectView->Fetch(x, y).value != Expected ||
          IndexedView->Fetch(x, y).value != Expected)
      {
        return false;
      }
    }
  }
  return true;
}

/// @brief
/// 最小形状、範囲外ID・色番号、容量不足と寸法のオーバーフローを検証する。
constexpr bool CheckBoundaries()
{
  constexpr Rgb565 Color{255, 0, 0};
  constexpr Rgb565 Palette[] = {Color};
  constexpr IndexBlock Valid[] = {{{0, 0, 0, 0}}};
  constexpr IndexBlock Invalid[] = {{{0, 0, 0, 1}}};
  std::array<Block, 2> output{};
  output[1][3].value = 1234;
  if (ExpandVqDictionary<Rgb565>(Invalid, Palette, output) ||
      ExpandVqDictionary<Rgb565>(Valid, {}, output) ||
      ExpandVqDictionary<Rgb565>({}, Palette, output) ||
      ExpandVqDictionary<Rgb565>(Valid, Palette, {}) ||
      output[0][0].value != 0 ||
      !ExpandVqDictionary<Rgb565>(Valid, Palette, output) ||
      output[1][3].value != 1234)
  {
    return false;
  }
  constexpr auto Max = std::numeric_limits<std::size_t>::max();
  constexpr std::uint8_t Ids[] = {0, 0};
  constexpr std::uint8_t BadId[] = {1};
  const auto OneId = std::span(Ids).first(1);
  const auto OneBlock = std::span(output).first(1);
  const auto Image = View::Create(1, 1, OneId, OneBlock);
  std::array<Rgb565, 257> largePalette{};
  std::array<IndexBlock, 257> largeIndices{};
  std::array<Block, 257> largeDictionary{};
  return Image && Image->Fetch(0, 0).value == Color.value &&
         !View::Create(1, 1, BadId, OneBlock) &&
         !View::Create(1, 1, OneId, {}) && !View::Create(1, 1, Ids, OneBlock) &&
         !View::Create(3, 2, OneId, OneBlock) &&
         !View::Create(0, 1, OneId, OneBlock) &&
         !View::Create(1, 0, OneId, OneBlock) &&
         !View::Create(Max, Max, OneId, OneBlock) &&
         !View::Create(1, 1, OneId, largeDictionary) &&
         !ExpandVqDictionary<Rgb565>(largeIndices, Palette, largeDictionary) &&
         !ExpandVqDictionary<Rgb565>(Valid, largePalette, output);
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
