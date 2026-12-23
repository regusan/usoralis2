#include <usoralis/Renderer.hpp>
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

constexpr std::array<VqBlock<std::uint16_t>, 3> Dictionary{
    VqBlock<std::uint16_t>{10, 20, 30, 40},
    {100, 110, 120, 130},
    {40, 130, 20, 110}};

/// @brief 奇数寸法の端まで、各レベルのID面と同じ直接色辞書から読む。
constexpr bool CheckLevels()
{
  constexpr std::array<std::uint8_t, 8> Ids{0, 1, 1, 0, 0, 1, 1, 2};
  const BlockIds IdBytes{Ids};
  const std::array<BlockIds, 3> Levels{IdBytes.first(6), IdBytes.subspan(6, 1),
                                       IdBytes.last(1)};

  const auto Direct = View::Create(3, 5, Levels, Dictionary);
  if (!Direct || Direct->LevelCount() != Levels.size() ||
      Direct->Level(Levels.size()) ||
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
  if (!Base || !Half || !Last || Base->width != 3 || Base->height != 5 ||
      Half->width != 1 || Half->height != 2 || Last->width != 1 ||
      Last->height != 1)
  {
    return false;
  }
  for (std::size_t y = 0; y < Expected.size(); ++y)
  {
    for (std::size_t x = 0; x < Expected[y].size(); ++x)
    {
      if (Base->texture.Fetch(x, y) != Expected[y][x])
      {
        return false;
      }
    }
  }
  return Half->texture.Fetch(0, 0) == 100 && Half->texture.Fetch(0, 1) == 120 &&
         Last->texture.Fetch(0, 0) == 40;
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
  // 斜めの(1,1)は長さ√2でなく最大成分1として扱う。
  constexpr Case Cases[] = {
      {{}, {}, 0},
      {{-Tiny, Tiny}, {}, 0},
      {{.125f, 0}, {0, .25f}, 0},
      {{.124f, .25f}, {}, 0},
      {{.125f, .25f}, {}, 0},
      {{.126f, .25f}, {}, 0},
      {{.25f, 0}, {0, .5f}, 1},
      {{}, {0, -.5f}, 1},
      {{.249f, .50f}, {}, 1},
      {{.25f, .50f}, {}, 1},
      {{.251f, .50f}, {}, 1},
      {{}, {-.49f, -1}, 2},
      {{}, {-.5f, -1}, 2},
      {{}, {-.51f, -1}, 2},
      {{.1767f, 0}, {}, 0},
      {{.1768f, 0}, {}, 1},
      {{}, {0, -.72f}, 2},
      {{}, {0, -1.5f}, 3},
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

struct Vertex
{
  usoralis::Vec4 clipPosition;
  usoralis::Vec2 uv;
};

struct Input
{
  usoralis::Gradient<usoralis::Vec2> uv;
};

struct Empty
{
};

Vertex Transform(const Vertex& v, const Empty&)
{
  return v;
}

std::uint16_t Shade(const Input& in, const View& texture)
{
  const auto& dx = in.uv.dx;
  const auto& dy = in.uv.dy;
  const auto Level =
      texture.Level(texture.SelectLevel({dx.x, dx.y}, {dy.x, dy.y}));
  if (!Level)
  {
    return 0;
  }
  const auto X = static_cast<std::size_t>(in.uv.value.x *
                                          static_cast<float>(Level->width));
  const auto Y = static_cast<std::size_t>(in.uv.value.y *
                                          static_cast<float>(Level->height));
  return Level->texture.Fetch(X, Y);
}

/// @brief
/// VSの素のUVからPSが勾配を受け、斜め方向でも最大成分で選んだ段を実際に描く。
bool CheckPixelShader()
{
  using namespace usoralis;
  constexpr int Side = 4;
  constexpr std::array<std::uint8_t, 16> Base{};
  constexpr std::array<std::uint8_t, 4> Half{1, 1, 1, 1};
  constexpr std::array<std::uint8_t, 1> Quarter{2};
  const std::array<BlockIds, 3> Levels{Base, Half, Quarter};
  const auto Texture = View::Create(8, 8, Levels, Dictionary);
  if (!Texture)
  {
    return false;
  }
  constexpr Vec4 Clip[] = {{-1, 1, 0, 1}, {1, 1, 0, 1}, {-1, -1, 0, 1}};
  // 下に1画素進むとUとVがともに2テクセル増える。最大成分ならLOD1。
  constexpr Vec2 Uvs[] = {{0, 0}, {0, 0}, {1, 1}};
  const Stream Streams[] = {SoA("clipPosition", Clip), SoA("uv", Uvs)};
  constexpr std::uint16_t Indices[] = {0, 1, 2};
  const Mesh Mesh{Streams, Indices, std::size(Clip)};
  const Empty Uniform{};
  const auto Vs = MakeVertexShader<Transform>()(Uniform);
  const auto Ps = MakePixelShader<Shade>()(*Texture);
  Pipeline pipeline;
  MeshBinding binding;
  RenderStorage<4096, alignof(std::max_align_t)> scratch;
  auto ctx = scratch.Context();
  std::array<std::uint16_t, Side * Side> color{};
  return PreparePipeline(pipeline, Vs, Ps) == DrawResult::Success &&
         BindMesh(binding, pipeline, Mesh) == DrawResult::Success &&
         Draw(ctx, pipeline, binding, Vs, Ps,
              BufferView{color, Side, Side, Side}) == DrawResult::Success &&
         color[0] == Dictionary[1][0] && color[Side] == Dictionary[1][3] &&
         color.back() == 0;
}

static_assert(CheckLevels());
static_assert(CheckThinLevels());
static_assert(CheckInvalidLevels());
static_assert(CheckSelection());
}  // namespace

int main()
{
  return CheckLevels() && CheckThinLevels() && CheckInvalidLevels() &&
                 CheckSelection() && CheckPixelShader()
             ? 0
             : 1;
}
