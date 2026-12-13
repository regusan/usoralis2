#pragma once

#include <glm/vec3.hpp>

#include <cstddef>
#include <cstdint>

namespace usoralis::example::bunny
{

/// @brief Stanford Bunnyの最高解像度メッシュ。
/// @note Stanford Computer Graphics Laboratory, bun_zipper.ply.
/// https://graphics.stanford.edu/data/3Dscanrep/
/// 研究用途・無償再配布用。商用利用にはStanfordの許可が必要。
inline constexpr size_t VertexCount = 35947;
inline constexpr size_t TriangleCount = 69451;

// clang-format off
inline constexpr glm::vec3 Positions[VertexCount] = {
#include "bunny/Positions0.inc"
#include "bunny/Positions1.inc"
#include "bunny/Positions2.inc"
#include "bunny/Positions3.inc"
#include "bunny/Positions4.inc"
#include "bunny/Positions5.inc"
};
inline constexpr glm::vec3 Normals[VertexCount] = {
#include "bunny/Normals0.inc"
#include "bunny/Normals1.inc"
#include "bunny/Normals2.inc"
#include "bunny/Normals3.inc"
#include "bunny/Normals4.inc"
#include "bunny/Normals5.inc"
};
inline constexpr uint16_t Indices[TriangleCount * 3] = {
#include "bunny/Indices0.inc"
#include "bunny/Indices1.inc"
#include "bunny/Indices2.inc"
#include "bunny/Indices3.inc"
#include "bunny/Indices4.inc"
#include "bunny/Indices5.inc"
};
// clang-format on

}  // namespace usoralis::example::bunny
