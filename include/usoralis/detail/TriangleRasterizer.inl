#pragma once

namespace usoralis
{
template <class In>
template <class Span>
void ScreenTriangle<In>::ForEachSpan(RasterBounds bounds, Span&& span) const
{
  if (bounds.x0 >= bounds.x1 || bounds.y0 >= bounds.y1)
  {
    return;
  }
  detail::CoverageSetup setup;
  if (detail::SetupCoverage(screen, bounds, setup))
  {
    detail::WalkScanline2(setup,
                          [&](int y, int x0, int x1)
                          {
                            span(y, x0, x1);
                          });
    return;
  }

  // 整数カバレッジの範囲外。辺の交点を求め、整数化する前に範囲を制限する。
  // 両経路とも左・上を含み、右・下を除く。水平辺は交点に数えない。
  for (int y = bounds.y0; y < bounds.y1; ++y)
  {
    const double Py = static_cast<double>(y) + 0.5;
    double left = bounds.x1, right = bounds.x0;
    for (size_t i = 0; i < screen.size(); ++i)
    {
      auto a = screen[i], b = screen[(i + 1) % screen.size()];
      if (a.y > b.y)
      {
        std::swap(a, b);
      }
      if (!(a.y <= Py && Py < b.y))
      {
        continue;
      }
      const double T = (Py - a.y) / (static_cast<double>(b.y) - a.y);
      const double X = a.x + (static_cast<double>(b.x) - a.x) * T;
      left = std::min(left, X);
      right = std::max(right, X);
    }
    if (left < right)
    {
      auto pixel = [bounds](double x)
      {
        return static_cast<int>(std::clamp(std::ceil(x - 0.5),
                                           static_cast<double>(bounds.x0),
                                           static_cast<double>(bounds.x1)));
      };
      const int X0 = pixel(left), X1 = pixel(right);
      if (X0 < X1)
      {
        span(y, X0, X1);
      }
    }
  }
}

template <class In>
auto ScreenTriangle<In>::MakeInterpolator() const
{
  const float InvArea = 1.0f / detail::Edge(screen[0], screen[1], screen[2]);
  const auto B0 = detail::MakeWeightPlane(screen[1], screen[2], InvArea);
  const auto B1 = detail::MakeWeightPlane(screen[2], screen[0], InvArea);
  const auto Planes = detail::MakeAttributePlanes(values, invW, B0, B1);
  float qDx = 0, qDy = 0;
  if constexpr (detail::HasPerspective<Values>())
  {
    qDx = (invW[0] - invW[2]) * B0.dx + (invW[1] - invW[2]) * B1.dx;
    qDy = (invW[0] - invW[2]) * B0.dy + (invW[1] - invW[2]) * B1.dy;
  }
  return [Planes, origin = screen[2], qBase = invW[2], qDx, qDy](int x, int y)
  {
    const float Px = static_cast<float>(x) + 0.5f - origin.x;
    const float Py = static_cast<float>(y) + 0.5f - origin.y;
    const auto Raw = detail::StartAttributes(Planes, Px, Py);
    float reciprocal = 1.0f;
    if constexpr (detail::HasPerspective<Values>())
    {
      reciprocal = 1.0f / (qBase + qDx * Px + qDy * Py);
    }
    return detail::ResolveInputs<In>(Raw, Planes, reciprocal, qDx, qDy);
  };
}
}  // namespace usoralis
