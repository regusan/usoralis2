#include "Triangle.hpp"

namespace samples::triangle
{
usoralis::Mesh Geometry()
{
  // Meshの全ての参照先は、戻り値よりも長く保持する。
  static constexpr usoralis::Vec4 Positions[] = {
      {-.78f, -.72f, 0, 1}, {.78f, -.72f, 0, 1}, {0, .8f, 0, 1}};
  static constexpr std::uint16_t Indices[] = {0, 1, 2};
  static const usoralis::Stream Streams[] = {
      usoralis::SoA("position", Positions)};
  return {Streams, Indices, 3};
}
const Tone& Material()
{
  static constexpr Tone Orange{{253, 155, 69}};
  return Orange;
}

usoralis::Color Background()
{
  return {18, 25, 38};
}
}  // namespace samples::triangle
