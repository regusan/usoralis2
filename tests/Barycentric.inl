/// @brief 重心座標方式の比較用ラスタカーネル。
template <auto Main>
void RasterBarycentricKernel(const RasterJob& job)
{
  using S = Signature<decltype(Main)>;
  using In = typename S::In;
  using Pixel = typename S::Out;
  auto* const Pixels = static_cast<Pixel*>(job.target.data);
  const auto& uniform = *static_cast<const typename S::Uniform*>(job.uniform);
  for (size_t t = 0; t < job.indices.size(); t += 3)
  {
    std::array<Vec2, 3> p, screen;
    std::array<float, 3> invW, ndcZ;
    std::array<In, 3> values;
    bool valid = true;
    for (int i = 0; i < 3; ++i)
    {
      const auto V = job.indices[t + i];
      const auto Clip = Load<Vec4>(job.position, V);
      // 実験版では正の有限w
      if (!(Clip.w > 0 && Clip.w <= 3.402823466e38f))
      {
        valid = false;
        break;
      }
      invW[i] = 1.0f / Clip.w;
      ndcZ[i] = Clip.z * invW[i];
      p[i] = {Clip.x * invW[i], Clip.y * invW[i]};
      screen[i] = {
          static_cast<float>(job.region.x) +
              (p[i].x + 1) * (static_cast<float>(job.region.width) * 0.5f),
          static_cast<float>(job.region.y) +
              (1 - p[i].y) * (static_cast<float>(job.region.height) * 0.5f)};
      // 非有限座
      if (!(screen[i].x >= -3.402823466e38f && screen[i].x <= 3.402823466e38f &&
            screen[i].y >= -3.402823466e38f && screen[i].y <= 3.402823466e38f))
      {
        valid = false;
        break;
      }
      values[i] = Gather<In>(job.varying, V);
    }
    if (!valid)
    {
      continue;
    }
    CoverageSetup coverage;
    if (!SetupCoverage(screen, job.region.bounds, coverage))
    {
      RasterLegacyTriangle<Main>(job, p, invW, ndcZ, values, uniform);
      continue;
    }
    if (coverage.box.x0 >= coverage.box.x1 ||
        coverage.box.y0 >= coverage.box.y1)
    {
      continue;
    }
    const float Area = Edge(screen[0], screen[1], screen[2]);
    if (Area == 0)
    {
      continue;
    }
    const float InvArea = 1.0f / Area;
    const auto B0 = MakeWeightPlane(screen[1], screen[2], InvArea);
    const auto B1 = MakeWeightPlane(screen[2], screen[0], InvArea);
    auto shade = [&](Pixel* dst, float w0, float w1)
    {
      const Vec4 B{w0, w1, 1.0f - w0 - w1, 0};
      Vec4 corrected = B;
      if constexpr (HasPerspective<In>())
      {
        const float N0 = B.x * invW[0], N1 = B.y * invW[1], N2 = B.z * invW[2];
        const float R = 1.0f / (N0 + N1 + N2);
        corrected = {N0 * R, N1 * R, N2 * R, 0};
      }
      *dst = Main(Interpolate(values, B, corrected), uniform);
    };
    auto span = [&](int y, int left, int right)
    {
      const float Py = static_cast<float>(y) + 0.5f,
                  Px = static_cast<float>(left) + 0.5f;
      float w0 = B0.dx * Px + B0.dy * Py + B0.base,
            w1 = B1.dx * Px + B1.dy * Py + B1.base;
      auto* dst = Pixels + static_cast<size_t>(y) * job.target.stride + left;
      for (int x = left; x < right; ++x)
      {
        shade(dst++, w0, w1);
        w0 += B0.dx;
        w1 += B1.dx;
      }
    };
    WalkScanline2(coverage, span);
  }
}
