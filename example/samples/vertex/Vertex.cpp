#include "Vertex.hpp"

#include <initializer_list>

namespace samples::vertex
{
namespace
{
constexpr float Upper = .75f, Lower = .66f;
}  // namespace

Mesh TextureGeometry(bool screenAligned)
{
  // 近辺はw=1、遠辺はw=2.6。同じ平面を構成する二枚の三角形。
  static constexpr float Far = 2.6f;
  static constexpr Vec4 Positions[] = {{-.90f, -.80f, 0, 1},
                                       {.90f, -.80f, 0, 1},
                                       {1.12f, .68f * Far, 0, Far},
                                       {-.68f, .68f * Far, 0, Far}};
  static constexpr Vec2 Uvs[] = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};
  static constexpr uint16_t Indices[] = {0, 1, 2, 0, 2, 3};
  static constexpr Vec4 Rectangle[] = {
      {-1, -1, 0, 1}, {1, -1, 0, 1}, {1, 1, 0, 1}, {-1, 1, 0, 1}};
  static const Stream Streams[] = {SoA("position", Positions), SoA("uv", Uvs)};
  static const Stream SwatchStreams[] = {SoA("position", Rectangle),
                                         SoA("uv", Uvs)};
  return screenAligned ? Mesh{SwatchStreams, Indices, 4}
                       : Mesh{Streams, Indices, 4};
}

namespace
{
consteval auto PadSource()
{
  std::array<Color, LandingPadSize * LandingPadSize> texels{};
  for (int y = 0; y < LandingPadSize; ++y)
  {
    for (int x = 0; x < LandingPadSize; ++x)
    {
      // 着陸標識。左右の異なる縁取り、前進矢印、接地帯でUV歪みを比較する。
      const int edge = std::min({x, y, 63 - x, 63 - y});
      Color ink = ((x / 8 + y / 8) & 1) ? Color{54, 80, 90} : Color{46, 70, 81};
      if (x % 16 == 0 || y % 16 == 0)
      {
        ink = {32, 52, 65};
      }
      if (edge < 2)
      {
        ink = {26, 43, 51};
      }
      else if (edge < 5)
      {
        ink = (x + y) % 10 < 6 ? Color{255, 188, 73} : Color{79, 65, 54};
      }
      else if (x == 7 || x == 56)
      {
        ink = x == 7 ? Color{73, 221, 191} : Color{242, 146, 66};
      }
      const int dx = x - 32;
      const int dy = y - 29;
      const int r2 = dx * dx + dy * dy;
      if (r2 >= 15 * 15 && r2 <= 18 * 18)
      {
        ink = {209, 231, 216};
      }
      if ((dy >= -11 && dy <= 0 && std::abs(dx) <= dy + 11) ||
          (dy >= 0 && dy <= 11 && std::abs(dx) <= 3))
      {
        ink = {84, 236, 198};
      }
      if (y >= 50 && y <= 55 && x >= 13 && x <= 51 && (x - 13) % 8 < 4)
      {
        ink = {247, 222, 166};
      }
      texels[y * LandingPadSize + x] = ink;
    }
  }
  return texels;
}

constexpr int HalfSize = LandingPadSize / 2;
constexpr size_t BaseIds = LandingPadSize * LandingPadSize / 4;
constexpr size_t HalfIds = HalfSize * HalfSize / 4;

/// @brief 64²の元絵と32²の面積平均から共通の直接色辞書を作る。
consteval auto EncodeLandingPad()
{
  struct Encoded
  {
    std::array<VqBlock<Rgb565>, 256> dictionary{};
    std::array<uint8_t, BaseIds + HalfIds> ids{};
    size_t count = 0;
    bool full = false;
  };
  const auto Source = PadSource();
  std::array<Color, HalfSize * HalfSize> half{};
  for (int y = 0; y < HalfSize; ++y)
  {
    for (int x = 0; x < HalfSize; ++x)
    {
      const auto First = (2 * y) * LandingPadSize + 2 * x;
      const auto Average = [&]<auto Channel>()
      {
        const unsigned sum = Source[First].*Channel +
                             Source[First + 1].*Channel +
                             Source[First + LandingPadSize].*Channel +
                             Source[First + LandingPadSize + 1].*Channel;
        return static_cast<uint8_t>((sum + 2u) / 4u);
      };
      half[y * HalfSize + x] = {Average.operator()<&Color::r>(),
                                Average.operator()<&Color::g>(),
                                Average.operator()<&Color::b>()};
    }
  }
  Encoded out;
  size_t cursor = 0;
  const auto encode = [&](std::span<const Color> image, int side)
  {
    for (int y = 0; y < side; y += 2)
    {
      for (int x = 0; x < side; x += 2)
      {
        const auto I = y * side + x;
        const VqBlock<Rgb565> Block{Rgb565{image[I]}, Rgb565{image[I + 1]},
                                    Rgb565{image[I + side]},
                                    Rgb565{image[I + side + 1]}};
        size_t id = 0;
        for (; id < out.count; ++id)
        {
          const auto& entry = out.dictionary[id];
          if (entry[0].value == Block[0].value &&
              entry[1].value == Block[1].value &&
              entry[2].value == Block[2].value &&
              entry[3].value == Block[3].value)
          {
            break;
          }
        }
        if (id == out.dictionary.size())
        {
          out.full = true;
          return;
        }
        if (id == out.count)
        {
          out.dictionary[out.count++] = Block;
        }
        out.ids[cursor++] = static_cast<uint8_t>(id);
      }
    }
  };
  encode(Source, LandingPadSize);
  if (!out.full)
  {
    encode(half, HalfSize);
  }
  return out;
}
}  // namespace

const Texture& LandingPad()
{
  constexpr auto Encoded = EncodeLandingPad();
  static_assert(!Encoded.full && Encoded.count == 238);
  // 実行時に保持するのは使った辞書とID面だけ。64²の元絵はバイナリに置かない。
  static constexpr auto Dictionary = [&]
  {
    std::array<VqBlock<Rgb565>, Encoded.count> out{};
    std::copy_n(Encoded.dictionary.begin(), Encoded.count, out.begin());
    return out;
  }();
  static constexpr auto Ids = Encoded.ids;
  static constexpr Texture::BlockIds Bytes{Ids};
  static constexpr std::array Levels{Bytes.first(BaseIds), Bytes.last(HalfIds)};
  static constexpr auto Pad =
      Texture::Create(LandingPadSize, LandingPadSize, Levels, Dictionary);
  static_assert(Pad.has_value());
  return *Pad;
}

Mesh PackedGeometry(bool packed)
{
  static constexpr Packed2 Points[] = {
      {-768, -640}, {768, -640}, {590, 640}, {-590, 640}};
  static constexpr Vec2 FloatPoints[] = {{-.75f, -.625f},
                                         {.75f, -.625f},
                                         {590.0f / 1024, .625f},
                                         {-590.0f / 1024, .625f}};
  static constexpr uint16_t Indices[] = {0, 1, 2, 0, 2, 3};
  static const Stream Streams[] = {SoA("position", Points)};
  static const Stream FloatStreams[] = {SoA("position", FloatPoints)};
  const Mesh PackedMesh{Streams, Indices, 4};
  const Mesh FloatMesh{FloatStreams, Indices, 4};
  return packed ? PackedMesh : FloatMesh;
}
namespace
{
// 1頂点につきボーン1個。各凸多角形は三角形ファンに変換してROMに置く。
enum Finish : uint8_t
{
  Charcoal,
  Steel,
  Silver,
  Rust,
  Orange,
  Gold,
  Enamel,
  Mint
};
struct ArmAsset
{
  Vec2 positions[192]{};
  uint8_t bones[192]{}, materials[192]{};
  uint16_t indices[384]{};
  uint16_t vertexCount{}, indexCount{};

  constexpr void Face(uint8_t bone, Finish finish,
                      std::initializer_list<Vec2> points)
  {
    const auto first = vertexCount;
    for (const auto& p : points)
    {
      positions[vertexCount] = p;
      bones[vertexCount] = bone;
      materials[vertexCount++] = finish;
    }
    for (uint16_t i = first + 2; i < vertexCount; ++i)
    {
      indices[indexCount++] = first;
      indices[indexCount++] = i - 1;
      indices[indexCount++] = i;
    }
  }

  constexpr void Box(uint8_t bone, Finish finish, float x, float y, float w,
                     float h)
  {
    Face(bone, finish, {{x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}});
  }

  constexpr void Ring(uint8_t bone, Finish finish, float x, float y, float r)
  {
    const float d = .4142f * r;
    Face(bone, finish,
         {{x - r, y - d},
          {x - d, y - r},
          {x + d, y - r},
          {x + r, y - d},
          {x + r, y + d},
          {x + d, y + r},
          {x - d, y + r},
          {x - r, y + d}});
  }

  constexpr void Motor(uint8_t bone, float x, float radius)
  {
    Ring(bone, Charcoal, x, 0, radius);
    Ring(bone, Silver, x, 0, radius * .78f);
    Ring(bone, Steel, x, 0, radius * .58f);
    Ring(bone, Mint, x, 0, radius * .26f);
  }
};

constexpr ArmAsset MakeArm()
{
  ArmAsset arm{};
  // 据え付け台と肩。ベースだけは動かない。
  arm.Face(0, Steel,
           {{-.32f, -.20f}, {.32f, -.20f}, {.27f, -.09f}, {-.27f, -.09f}});
  arm.Box(0, Silver, -.32f, -.21f, .64f, .035f);
  arm.Face(0, Rust,
           {{-.20f, -.10f}, {.20f, -.10f}, {.12f, .13f}, {-.12f, .13f}});
  // 肩・肘のリンクは、濃い側面、塗装したカバー、配管の順で重ねる。
  arm.Face(1, Rust,
           {{-.09f, -.14f},
            {.50f, -.14f},
            {.74f, -.085f},
            {.74f, .11f},
            {.12f, .18f},
            {-.09f, .12f}});
  arm.Face(1, Orange,
           {{-.05f, -.04f},
            {.56f, -.06f},
            {.70f, .01f},
            {.66f, .095f},
            {.12f, .18f},
            {-.05f, .12f}});
  arm.Face(1, Gold, {{.14f, .12f}, {.62f, .06f}, {.63f, .09f}, {.14f, .16f}});
  arm.Box(1, Charcoal, .18f, -.114f, .33f, .035f);
  for (int i = 0; i < 3; ++i)
  {
    arm.Box(1, Enamel, .19f + .065f * i, -.003f, .032f, .069f);
  }
  arm.Face(2, Steel,
           {{0, -.11f},
            {.55f, -.10f},
            {.67f, -.05f},
            {.66f, .08f},
            {.09f, .14f},
            {0, .12f}});
  arm.Face(2, Enamel,
           {{.055f, -.025f},
            {.51f, -.043f},
            {.64f, .005f},
            {.55f, .082f},
            {.09f, .14f}});
  arm.Box(2, Charcoal, .13f, -.085f, .39f, .034f);
  arm.Box(2, Mint, .15f, .026f, .24f, .025f);
  // 左右に開いた爪。指先の内側に明るい接触面を付ける。
  arm.Box(3, Steel, .013f, -.092f, .18f, .184f);
  for (const float side : {-1.f, 1.f})
  {
    arm.Face(3, Orange,
             {{.12f, .035f * side},
              {.25f, .11f * side},
              {.23f, .17f * side},
              {.11f, .10f * side}});
    arm.Face(3, Silver,
             {{.23f, .17f * side},
              {.39f, .145f * side},
              {.426f, .080f * side},
              {.25f, .11f * side}});
    arm.Face(3, Enamel,
             {{.36f, .10f * side},
              {.426f, .080f * side},
              {.40f, .045f * side},
              {.35f, .065f * side}});
  }
  arm.Motor(1, 0, .17f);
  arm.Motor(2, 0, .14f);
  arm.Motor(3, 0, .105f);
  return arm;
}
}  // namespace

Mesh ArmGeometry()
{
  static constexpr ArmAsset Arm = MakeArm();
  static const Stream Streams[] = {SoA("bindPosition", Arm.positions),
                                   SoA("bone", Arm.bones),
                                   SoA("material", Arm.materials)};
  return {Streams, std::span(Arm.indices).first(Arm.indexCount),
          Arm.vertexCount};
}
Skeleton Pose(float time, float aspect)
{
  Skeleton pose{};
  pose.aspectCorrection = aspect;
  const float UpperAngle = 1.23f + .50f * time;
  const float LowerAngle = UpperAngle - (.90f - .30f * time);
  const float HandAngle = LowerAngle - (.70f + 1.30f * time);
  const auto Direction = [](float angle)
  {
    return Vec2{std::cos(angle), std::sin(angle)};
  };

  // 肩→肘→手首の順に、親の終点を子の原点として使う。
  auto& [base, upper, lower, hand] = pose.bones;
  base = {{-.45f, -.54f}, {1, 0}};
  upper = {base.origin, Direction(UpperAngle)};
  lower = {upper.origin + Upper * upper.along, Direction(LowerAngle)};
  hand = {lower.origin + Lower * lower.along, Direction(HandAngle)};
  return pose;
}
}  // namespace samples::vertex
