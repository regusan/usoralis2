#pragma once
#include <array>
#include <cstdint>
#include <span>
#include "shader.hpp"
namespace demo
{
struct Vertex
{
  ak::Vec3 p, n;
  ak::Vec2 uv;
};
struct Tri
{
  uint32_t m;
  Vertex v[3];
};
struct Camera
{
  char name[96];
  ak::Vec3 eye, forward, up;
  float fovX;
};
static_assert(sizeof(Tri) == 100 && sizeof(Camera) == 136);
}  // namespace demo
