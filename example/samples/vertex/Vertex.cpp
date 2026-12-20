#include "Vertex.hpp"
namespace samples::vertex
{
namespace
{
constexpr float Upper = .66f, Lower = .59f, Hand = .30f;
}  // namespace

Mesh TextureGeometry()
{
  static constexpr Vec4 Positions[] = {
      {-.82f, -.72f, 0, 1}, {.82f, -.72f, 0, 1}, {0, 3.44f, 0, 4}};
  static constexpr Vec2 Uvs[] = {{0, 0}, {1, 0}, {.5f, 1}};
  static constexpr uint16_t Indices[] = {0, 1, 2};
  static const Stream Streams[] = {SoA("position", Positions), SoA("uv", Uvs)};
  return {Streams, Indices, 3};
}
Texture MakeChecker()
{
  Texture texture;
  for (int y = 0; y < Texture::Size; ++y)
  {
    for (int x = 0; x < Texture::Size; ++x)
    {
      texture.texels[y * Texture::Size + x] =
          ((x ^ y) & 1) ? Color{39, 85, 107} : Color{153, 253, 220};
    }
  }
  return texture;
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
Mesh ArmGeometry()
{
  static constexpr Vec2 Points[] = {
      {-.07f, -.12f},         {Upper + .08f, -.10f}, {Upper + .08f, .10f},
      {-.07f, .12f},          {-.08f, -.10f},        {Lower + .065f, -.078f},
      {Lower + .065f, .078f}, {-.08f, .10f},         {-.05f, -.078f},
      {Hand, -.125f},         {Hand, .065f},         {-.05f, .078f},
  };
  static constexpr uint8_t Bones[] = {0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2};
  static constexpr uint16_t Indices[] = {0, 1, 2, 0, 2, 3,  4, 5,  6,
                                         4, 6, 7, 8, 9, 10, 8, 10, 11};
  static const Stream Streams[] = {SoA("bindPosition", Points),
                                   SoA("bone", Bones)};
  return {Streams, Indices, 12};
}
Skeleton Pose(float time, float aspect)
{
  Skeleton pose{};
  pose.aspectCorrection = aspect;
  const float UpperAngle = -.15f + .7f * time;
  const float LowerAngle = UpperAngle + 1.52f * time;
  const float HandAngle = LowerAngle + .63f * time;
  const auto Direction = [](float angle)
  {
    return Vec2{std::cos(angle), std::sin(angle)};
  };

  // 肩→肘→手首の順に、親の終点を子の原点として使う。
  auto& [upper, lower, hand] = pose.bones;
  upper = {{-.66f, -.55f}, Direction(UpperAngle)};
  lower = {upper.origin + Upper * upper.along, Direction(LowerAngle)};
  hand = {lower.origin + Lower * lower.along, Direction(HandAngle)};

  return pose;
}
}  // namespace samples::vertex
