#include "MeshScene.hpp"

#include <iterator>

namespace samples::mesh
{
Mesh Geometry(bool quad)
{
  // 同じシェーダーを使える、異なる属性構成のMeshを2個用意
  static constexpr Vec2 PositionsA[] = {
      {-0.85f, -0.8f}, {0.85f, -0.8f}, {0, 0.85f}};
  static constexpr Vec2 PositionsB[] = {
      {-0.7f, -0.7f}, {0.7f, -0.7f}, {0.7f, 0.7f}, {-0.7f, 0.7f}};
  static constexpr Uv UvA[] = {{0, 0}, {1, 0}, {0.5f, 1}};
  static constexpr Uv UvB[] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
  static constexpr float Unused[] = {1, 1, 1};
  static constexpr uint16_t IndicesA[] = {0, 1, 2};
  static constexpr uint16_t IndicesB[] = {0, 1, 2, 0, 2, 3};
  static_assert(std::size(UvA) == std::size(PositionsA));
  static_assert(std::size(UvB) == std::size(PositionsB));
  static const Stream StreamsA[] = {SoA("position", PositionsA),
                                    SoA("unused", Unused), SoA("uv", UvA)};
  static const Stream StreamsB[] = {SoA("uv", UvB),
                                    SoA("position", PositionsB)};
  const Mesh MeshA{StreamsA, IndicesA, std::size(PositionsA)};
  const Mesh MeshB{StreamsB, IndicesB, std::size(PositionsB)};
  return quad ? MeshB : MeshA;
}
}  // namespace samples::mesh
