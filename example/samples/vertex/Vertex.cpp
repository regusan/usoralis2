#include "Vertex.hpp"

#include <algorithm>
#include <array>
#include <initializer_list>
#include <span>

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
  constexpr int ArtworkSize = 64;  // 模様を設計した座標系。
  constexpr int Width = LandingPadSize;
  const auto Height = texels.size() / Width;
  for (size_t row = 0; row < Height; ++row)
  {
    for (size_t column = 0; column < Width; ++column)
    {
      // 着陸標識。左右の異なる縁取り、前進矢印、接地帯でUV歪みを比較する。
      const int x = static_cast<int>(column * ArtworkSize / Width);
      const int y = static_cast<int>(row * ArtworkSize / Height);
      const int edge =
          std::min({x, y, ArtworkSize - 1 - x, ArtworkSize - 1 - y});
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
      texels[row * Width + column] = ink;
    }
  }
  return texels;
}

constexpr size_t BlockCount(size_t width, size_t height)
{
  return (width / 2 + width % 2) * (height / 2 + height % 2);
}

/// @brief 面積平均で半分に縮小し、奇数サイズでも末端の行と列を含める。
template <size_t Width, size_t Count>
consteval auto HalfImage(const std::array<Color, Count>& source)
{
  static_assert(Width > 0 && Count > 0 && Count % Width == 0);
  constexpr size_t Height = Count / Width;
  constexpr size_t OutWidth = std::max(size_t{1}, Width / 2);
  constexpr size_t OutHeight = std::max(size_t{1}, Height / 2);
  std::array<Color, OutWidth * OutHeight> out{};
  for (size_t y = 0; y < OutHeight; ++y)
  {
    const size_t Top = y * Height, Bottom = (y + 1) * Height;
    for (size_t x = 0; x < OutWidth; ++x)
    {
      const size_t Left = x * Width, Right = (x + 1) * Width;
      std::array<uint64_t, 3> sum{};
      for (size_t sy = Top / OutHeight; sy <= (Bottom - 1) / OutHeight; ++sy)
      {
        const size_t Dy = std::min(Bottom, (sy + 1) * OutHeight) -
                          std::max(Top, sy * OutHeight);
        for (size_t sx = Left / OutWidth; sx <= (Right - 1) / OutWidth; ++sx)
        {
          const size_t Dx = std::min(Right, (sx + 1) * OutWidth) -
                            std::max(Left, sx * OutWidth);
          const auto& Pixel = source[sy * Width + sx];
          const uint64_t Weight = static_cast<uint64_t>(Dx) * Dy;
          sum[0] += Weight * Pixel.r;
          sum[1] += Weight * Pixel.g;
          sum[2] += Weight * Pixel.b;
        }
      }
      out[y * OutWidth + x] = {
          static_cast<uint8_t>((sum[0] + Count / 2) / Count),
          static_cast<uint8_t>((sum[1] + Count / 2) / Count),
          static_cast<uint8_t>((sum[2] + Count / 2) / Count)};
    }
  }
  return out;
}

/// @brief 元絵と縮小した画像に共通の直接色辞書を作る。
template <size_t Width, size_t Count>
consteval auto BakeVq(const std::array<Color, Count>& source)
{
  static_assert(Width > 0 && Count > 0 && Count % Width == 0);
  constexpr size_t Height = Count / Width;
  constexpr size_t HalfWidth = std::max(size_t{1}, Width / 2);
  constexpr size_t HalfHeight = std::max(size_t{1}, Height / 2);
  constexpr bool HasMip = Width > 1 || Height > 1;
  struct Encoded
  {
    std::array<VqBlock<Rgb565>, 256> dictionary{};
    std::array<uint8_t, BlockCount(Width, Height) +
                            (HasMip ? BlockCount(HalfWidth, HalfHeight) : 0)>
        ids{};
    std::array<size_t, HasMip ? 2 : 1> levelSizes{};
    size_t count = 0;
    bool full = false;
  };

  Encoded out;
  size_t cursor = 0;
  const auto encode =
      [&](std::span<const Color> image, size_t width, size_t level)
  {
    const size_t Height = image.size() / width;
    out.levelSizes[level] = BlockCount(width, Height);
    for (size_t y = 0; y < Height; y += 2)
    {
      for (size_t x = 0; x < width; x += 2)
      {
        // 奇数幅・奇数高の末端は画像内の端のテクセルを複製して埋める。
        const size_t Right = std::min(x + 1, width - 1);
        const size_t Bottom = std::min(y + 1, Height - 1) * width;
        const size_t Top = y * width;
        const VqBlock<Rgb565> Block{
            Rgb565{image[Top + x]}, Rgb565{image[Top + Right]},
            Rgb565{image[Bottom + x]}, Rgb565{image[Bottom + Right]}};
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
  encode(source, Width, 0);
  if constexpr (HasMip)
  {
    if (!out.full)
    {
      encode(HalfImage<Width>(source), HalfWidth, 1);
    }
  }
  return out;
}
}  // namespace

const Texture& LandingPad()
{
  constexpr auto Source = PadSource();
  constexpr auto Encoded = BakeVq<LandingPadSize>(Source);
  static_assert(!Encoded.full, "VQ辞書の上限は256種類です。");
  // 実行時に保持するのは使った辞書とID面だけ。元絵はバイナリに置かない。
  static constexpr auto Dictionary = [&]
  {
    std::array<VqBlock<Rgb565>, Encoded.count> out{};
    std::copy_n(Encoded.dictionary.begin(), Encoded.count, out.begin());
    return out;
  }();
  static constexpr auto Ids = Encoded.ids;
  static constexpr Texture::BlockIds Bytes{Ids};
  static constexpr auto Levels = [&]
  {
    std::array<Texture::BlockIds, Encoded.levelSizes.size()> out{};
    size_t offset = 0;
    for (size_t level = 0; level < out.size(); ++level)
    {
      out[level] = Bytes.subspan(offset, Encoded.levelSizes[level]);
      offset += out[level].size();
    }
    return out;
  }();
  static constexpr auto Pad = Texture::Create(
      LandingPadSize, Source.size() / LandingPadSize, Levels, Dictionary);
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
