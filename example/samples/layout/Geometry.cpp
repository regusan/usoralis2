#include "Layout.hpp"

namespace samples::layout
{
/// @brief 共有できる矩形と立方体のインデックス。
const uint16_t QuadIndices[] = {0, 1, 2, 0, 2, 3};
const uint16_t BoxIndices[] = {0, 1, 2, 0, 2, 3, 4, 5, 6, 4, 6, 7,
                               0, 1, 5, 0, 5, 4, 1, 2, 6, 1, 6, 5,
                               2, 3, 7, 2, 7, 6, 3, 0, 4, 3, 4, 7};

const Vec3 Quad[] = {{-1, -1, 0}, {1, -1, 0}, {1, 1, 0}, {-1, 1, 0}};
const Vec3 Route[] = {{-0.90f, -0.4f, 0},
                      {-0.4f, -0.72f, 0},
                      {0.13f, 0.62f, 0},
                      {0.35f, 0.32f, 0}};
const Vec3 Player[] = {
    {0.03f, -0.13f, 0}, {0.47f, 0.10f, 0}, {0.38f, -0.34f, 0}};
const uint16_t Triangle[] = {0, 1, 2};
const Vec3 Ground[] = {
    {-1, -1, 0.6f}, {1, -1, 0.6f}, {1, -0.22f, 0.6f}, {-1, -0.22f, 0.6f}};
const Vec3 Foreground[] = {
    {-0.62f, -0.91f, -0.55f}, {0.05f, -0.91f, -0.55f}, {-0.25f, 0.04f, -0.55f}};
const Vec3 Peak[] = {{-1, -0.71f, 0}, {0.95f, -0.71f, 0}, {0.15f, 0.48f, 0}};

}  // namespace samples::layout
