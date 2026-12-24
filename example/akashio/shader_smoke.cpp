#include <cassert>
#include <iostream>
#include "shader.hpp"
int main(int argc, char** argv)
{
  using namespace ak;
  assert(argc == 2 && loadSky(argv[1]));
  Material m{};
  m.baseRGBA[0] = .45f;
  m.baseRGBA[1] = .35f;
  m.baseRGBA[2] = .3f;
  m.roughness = .45f;
  m.textureIndex = m.normalIndex = m.roughnessIndex = -1;
  Vec3 sun = normalize({.226253f, .816477f, .531202f});
  Vec3 n = {0, 0, 1}, p = {0, 0, 0}, eye = {2, -2, 2};
  auto check = [](Vec3 c)
  {
    assert(std::isfinite(c.x) && std::isfinite(c.y) && std::isfinite(c.z));
  };
  auto light = shade(m, {}, p, n, {0, 0}, eye, sun, 1),
       shadow = shade(m, {}, p, n, {0, 0}, eye, sun, 0, {0, 0, 0}, 1, 0);
  check(light);
  check(shadow);
  assert(luminance(light) > luminance(shadow));
  check(tonemap(light));
  m.flags = 1;
  check(shade(m, {}, p, n, {0, 0}, eye, sun, 1));
  check(sky({1, 0, 0}, sun));
  auto nearWave = waterSurface({7, 3, 0}, {0, 0, 1}, normalize({1, 0, .6f}), 5);
  auto farWave =
      waterSurface({7, 3, 0}, {0, 0, 1}, normalize({1, 0, .03f}), 800);
  check(nearWave.normal);
  check(farWave.normal);
  assert(farWave.roughness >= nearWave.roughness);
  std::cout << "water roughness near=" << nearWave.roughness
            << " far=" << farWave.roughness << "\n";
  std::cout << "lit=" << luminance(light) << " shadow=" << luminance(shadow)
            << " ratio=" << luminance(light) / luminance(shadow) << "\n";
}
