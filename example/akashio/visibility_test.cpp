#include "visibility.hpp"
#include <cassert>
int main()
{
  // 2mの四角板。Z=3mから真上の光を遮る。
  std::vector<ak::Material> mats(1);
  mats[0].baseRGBA[3] = 1;
  std::vector<demo::Tri> tris(2);
  using V = demo::Vertex;
  V a{{-1, -1, 3}, {0, 0, 1}, {}}, b{{1, -1, 3}, {0, 0, 1}, {}},
      c{{1, 1, 3}, {0, 0, 1}, {}}, d{{-1, 1, 3}, {0, 0, 1}, {}};
  tris[0] = {0, {a, b, c}};
  tris[1] = {0, {a, c, d}};
  demo::Visibility vis(tris, mats, {0, 0, 1});
  auto s = vis.sun({0, 0, 0}, {0, 0, 1}, {0, 0, 1});
  auto l = vis.sun({5, 0, 0}, {0, 0, 1}, {0, 0, 1});
  auto self = vis.sun({0, 0, 3}, {0, 0, 1}, {0, 0, 1});
  std::printf("shadow=%.3f direct=%.3f self=%.3f\n", s, l, self);
  assert(s < .25f && l > .95f && self > .95f);
  // ビューポートを大きくはみ出す三角形（クリップ後も遮蔽する）。
  tris[0] = {
      0,
      {V{{-10000, -10000, 3}, {0, 0, 1}, {}},
       V{{10000, -10000, 3}, {0, 0, 1}, {}}, V{{0, 10000, 3}, {0, 0, 1}, {}}}};
  tris.resize(1);
  demo::Visibility clipped(tris, mats, {0, 0, 1});
  auto cover = clipped.sun({0, 0, 0}, {0, 0, 1}, {0, 0, 1});
  std::printf("clipped coverage shadow=%.3f\n", cover);
  assert(cover < .25f);
}
