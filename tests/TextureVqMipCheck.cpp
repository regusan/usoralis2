#include <usoralis/TextureVq.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>

namespace
{
using usoralis::VqBlock;
using usoralis::VqUvStep;
using View = usoralis::VqMipTextureView<std::uint16_t>;
using BlockIds = View::BlockIds;

constexpr std::array<std::uint16_t, 8> Palette{10,  20,  30,  40,
                                               100, 110, 120, 130};
constexpr std::array<VqBlock<std::uint8_t>, 3> PaletteIds{
    VqBlock<std::uint8_t>{0, 1, 2, 3}, {4, 5, 6, 7}, {3, 7, 1, 5}};
constexpr std::array<VqBlock<std::uint16_t>, 3> Dictionary{
    VqBlock<std::uint16_t>{10, 20, 30, 40},
    {100, 110, 120, 130},
    {40, 130, 20, 110}};

/// @brief 奇数寸法の端まで、直接色と間接色を同じレベル列・辞書から読む。
constexpr bool CheckLevels()
{
  constexpr std::array<std::uint8_t, 8> Ids{0, 1, 1, 0, 0, 1, 1, 2};
  const BlockIds IdBytes{Ids};
  const std::array<BlockIds, 3> Levels{IdBytes.first(6), IdBytes.subspan(6, 1),
                                       IdBytes.last(1)};

  std::array<VqBlock<std::uint16_t>, 3> expanded{};
  if (!usoralis::ExpandVqDictionary<std::uint16_t>(PaletteIds, Palette,
                                                   expanded) ||
      expanded != Dictionary)
  {
    return false;
  }
  const auto Direct = View::Create(3, 5, Levels, Dictionary);
  const auto Indexed = View::Create(3, 5, Levels, expanded);
  if (!Direct || !Indexed || Direct->LevelCount() != Levels.size() ||
      Indexed->LevelCount() != Levels.size() || Direct->Level(Levels.size()) ||
      Direct->Level(std::numeric_limits<std::size_t>::max()))
  {
    return false;
  }

  constexpr std::array<std::array<std::uint16_t, 3>, 5> Expected{
      std::array<std::uint16_t, 3>{10, 20, 100},
      {30, 40, 120},
      {100, 110, 10},
      {120, 130, 30},
      {10, 20, 100}};

  const auto Base = Direct->Level(0);
  const auto Half = Direct->Level(1);
  const auto Last = Direct->Level(2);
  const auto IndexedBase = Indexed->Level(0);
  const auto IndexedHalf = Indexed->Level(1);
  const auto IndexedLast = Indexed->Level(2);
  if (!Base || !Half || !Last || !IndexedBase || !IndexedHalf || !IndexedLast ||
      Base->width != 3 || Base->height != 5 || Half->width != 1 ||
      Half->height != 2 || Last->width != 1 || Last->height != 1)
  {
    return false;
  }
  for (std::size_t y = 0; y < Expected.size(); ++y)
  {
    for (std::size_t x = 0; x < Expected[y].size(); ++x)
    {
      if (Base->texture.Fetch(x, y) != Expected[y][x] ||
          IndexedBase->texture.Fetch(x, y) != Expected[y][x])
      {
        return false;
      }
    }
  }
  return Half->texture.Fetch(0, 0) == 100 && Half->texture.Fetch(0, 1) == 120 &&
         Last->texture.Fetch(0, 0) == 40 &&
         IndexedHalf->texture.Fetch(0, 0) == 100 &&
         IndexedHalf->texture.Fetch(0, 1) == 120 &&
         IndexedLast->texture.Fetch(0, 0) == 40;
}

/// @brief 片方だけ1画素の連鎖と、最大ID255が利用できる辞書を確認する。
constexpr bool CheckThinLevels()
{
  constexpr auto LargeDictionary = []
  {
    std::array<VqBlock<std::uint16_t>, 256> blocks{};
    blocks[255] = {1, 2, 3, 4};
    return blocks;
  }();
  constexpr std::array<std::uint8_t, 4> Strip{255, 255, 255, 255};
  constexpr std::array<std::uint8_t, 2> Middle{255, 255};
  constexpr std::array<std::uint8_t, 1> LastIds{255};
  const std::array<BlockIds, 3> Levels{Strip, Middle, LastIds};
  const auto Vertical = View::Create(1, 7, Levels, LargeDictionary);
  const auto Horizontal = View::Create(7, 1, Levels, LargeDictionary);
  const auto Partial =
      View::Create(1, 7, std::span{Levels}.first(2), LargeDictionary);
  if (!Vertical || !Horizontal || !Partial || Vertical->LevelCount() != 3 ||
      Horizontal->LevelCount() != 3 || Partial->LevelCount() != 2 ||
      Partial->Level(2))
  {
    return false;
  }

  const auto Base = Vertical->Level(0);
  const auto Half = Vertical->Level(1);
  const auto Last = Vertical->Level(2);
  const auto Wide = Horizontal->Level(1);
  return Base && Half && Last && Wide && Base->texture.Fetch(0, 5) == 3 &&
         Base->texture.Fetch(0, 6) == 1 && Half->width == 1 &&
         Half->height == 3 && Half->texture.Fetch(0, 2) == 1 &&
         Wide->width == 3 && Wide->height == 1 &&
         Wide->texture.Fetch(1, 0) == 2 && Last->texture.Fetch(0, 0) == 1 &&
         Partial->SelectLevel({}, {0, 9}) == 1;
}

/// @brief 不正ID、余分なパディング、寸法・容量のあふれを拒否する。
constexpr bool CheckInvalidLevels()
{
  constexpr std::array<std::uint8_t, 3> Ids{0, 1, 3};
  constexpr std::size_t Max = std::numeric_limits<std::size_t>::max();
  constexpr std::array<VqBlock<std::uint16_t>, 257> TooMany{};
  const BlockIds IdBytes{Ids};
  const std::array<BlockIds, 1> Valid{IdBytes.first(2)};
  const std::array<BlockIds, 1> WithPadding{IdBytes};
  const std::array<BlockIds, 1> Invalid{IdBytes.last(2)};
  const std::array<BlockIds, 1> Empty{BlockIds{}};
  const std::array<BlockIds, 2> WrongSecondSize{Valid[0], Valid[0]};
  const std::array<BlockIds, 2> RepeatedTerminal{IdBytes.first(1),
                                                 IdBytes.first(1)};
  const std::array<BlockIds, 2> BadTail{Valid[0], IdBytes.last(1)};
  return !View::Create(3, 2, {}, Dictionary) &&
         !View::Create(3, 2, Valid, {}) &&
         !View::Create(3, 2, Valid, TooMany) &&
         !View::Create(0, 2, Valid, Dictionary) &&
         !View::Create(3, 0, Valid, Dictionary) &&
         !View::Create(3, 2, Empty, Dictionary) &&
         !View::Create(3, 2, WithPadding, Dictionary) &&
         !View::Create(3, 3, Valid, Dictionary) &&
         !View::Create(3, 2, Invalid, Dictionary) &&
         !View::Create(Max, 5, Valid, Dictionary) &&
         !View::Create(Max, Max, Valid, Dictionary) &&
         !View::Create(3, 2, WrongSecondSize, Dictionary) &&
         !View::Create(1, 1, RepeatedTerminal, Dictionary) &&
         !View::Create(3, 2, BadTail, Dictionary);
}

/// @brief 1画素当たりのUV差分から、最長軸・境界・異常値を検証する。
constexpr bool CheckSelection()
{
  constexpr std::array<std::uint8_t, 12> Ids{};
  constexpr float Inf = std::numeric_limits<float>::infinity();
  constexpr float Nan = std::numeric_limits<float>::quiet_NaN();
  constexpr float Max = std::numeric_limits<float>::max();
  constexpr float Tiny = std::numeric_limits<float>::denorm_min();
  const BlockIds IdBytes{Ids};
  const std::array<BlockIds, 4> Levels{IdBytes.first(8), IdBytes.subspan(8, 2),
                                       IdBytes.subspan(10, 1), IdBytes.last(1)};
  const auto Chain = View::Create(8, 4, Levels, Dictionary);
  const auto Single =
      View::Create(8, 4, std::span{Levels}.first(1), Dictionary);
  const auto Partial =
      View::Create(8, 4, std::span{Levels}.first(2), Dictionary);
  if (!Chain || !Single || !Partial)
  {
    return false;
  }

  struct Case
  {
    VqUvStep dx, dy;
    std::size_t want;
  };
  // 軸の長さの最大を用い、両軸の長さの二乗を足し合わせない。
  constexpr Case Cases[] = {
      {{}, {}, 0},
      {{-Tiny, Tiny}, {}, 0},
      {{.125f, 0}, {0, .25f}, 0},
      {{.124f, .25f}, {}, 0},
      {{.125f, .25f}, {}, 1},
      {{.126f, .25f}, {}, 1},
      {{.25f, 0}, {0, .5f}, 1},
      {{}, {0, -.5f}, 1},
      {{.249f, .50f}, {}, 1},
      {{.25f, .50f}, {}, 2},
      {{.251f, .50f}, {}, 2},
      {{}, {-.49f, -1}, 2},
      {{}, {-.5f, -1}, 3},
      {{}, {-.51f, -1}, 3},
      {{Max, -Max}, {}, 3},
      {{Inf, 0}, {}, 3},
      {{}, {-Inf, 0}, 3},
      {{Nan, Inf}, {}, 0},
      {{Inf, 0}, {0, Nan}, 0},
      {{0, Nan}, {1, 1}, 0},
      {{1, 1}, {Nan, 0}, 0},
  };
  for (const auto& item : Cases)
  {
    if (Chain->SelectLevel(item.dx, item.dy) != item.want ||
        Chain->SelectLevel(item.dy, item.dx) != item.want)
    {
      return false;
    }
  }
  return Single->SelectLevel({Max, Max}, {}) == 0 &&
         Partial->SelectLevel({Max, Max}, {}) == 1 &&
         Partial->SelectLevel({0, Nan}, {Max, Max}) == 0;
}

static_assert(CheckLevels());
static_assert(CheckThinLevels());
static_assert(CheckInvalidLevels());
static_assert(CheckSelection());
}  // namespace

int main()
{
  return CheckLevels() && CheckThinLevels() && CheckInvalidLevels() &&
                 CheckSelection()
             ? 0
             : 1;
}
