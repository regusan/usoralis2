/// @brief 重心座標方式の比較用ラスタカーネル。
template <auto Main>
void RasterBarycentricKernel(const RasterJob& job)
{
  using S = Signature<decltype(Main)>;
  using In = typename S::In;
  const auto& uniform = *static_cast<const typename S::Uniform*>(job.uniform);
  for (size_t t = 0; t < job.indices.size(); t += 3)
  {
    std::array<Vec2, 3> p, screen;
    std::array<float, 3> invW;
    std::array<In, 3> values;
    bool valid = true;
    for (int i = 0; i < 3; ++i)
    {
      const auto v = job.indices[t + i];
      const auto clip = Load<Vec4>(job.position, v);
      // 実験版では正の有限w
      if (!(clip.w > 0 && clip.w <= 3.402823466e38f))
      {
        valid = false;
        break;
      }
      invW[i] = 1.0f / clip.w;
      p[i] = {clip.x * invW[i], clip.y * invW[i]};
      screen[i] = {(p[i].x + 1) * (Framebuffer::Width * 0.5f),
                   (1 - p[i].y) * (Framebuffer::Height * 0.5f)};
      // 非有限座
      if (!(screen[i].x >= -3.402823466e38f && screen[i].x <= 3.402823466e38f &&
            screen[i].y >= -3.402823466e38f &&
            screen[i].y <= 3.402823466e38f))
      {
        valid = false;
        break;
      }
      values[i] = Gather<In>(job.varying, v);
    }
    if (!valid)
    {
      continue;
    }
    CoverageSetup coverage;
    if (!SetupCoverage(screen, coverage))
    {
      RasterLegacyTriangle<Main>(job, p, invW, values, uniform);
      continue;
    }
    if (coverage.box.x0 >= coverage.box.x1 ||
        coverage.box.y0 >= coverage.box.y1)
    {
      continue;
    }
    const float area = Edge(screen[0], screen[1], screen[2]);
    if (area == 0)
    {
      continue;
    }
    const float invArea = 1.0f / area;
    const auto b0 = MakeWeightPlane(screen[1], screen[2], invArea);
    const auto b1 = MakeWeightPlane(screen[2], screen[0], invArea);
    auto shade = [&](Color* dst, float w0, float w1)
    {
      const Vec4 b{w0, w1, 1.0f - w0 - w1, 0};
      Vec4 corrected = b;
      if constexpr (HasPerspective<In>())
      {
        const float n0 = b.x * invW[0], n1 = b.y * invW[1], n2 = b.z * invW[2];
        const float r = 1.0f / (n0 + n1 + n2);
        corrected = {n0 * r, n1 * r, n2 * r, 0};
      }
      *dst = Main(Interpolate(values, b, corrected), uniform);
    };
    auto span = [&](int y, int left, int right)
    {
      const float py = static_cast<float>(y) + 0.5f, px = static_cast<float>(left) + 0.5f;
      float w0 = b0.dx * px + b0.dy * py + b0.base,
            w1 = b1.dx * px + b1.dy * py + b1.base;
      auto* dst = &job.target.pixels[y * Framebuffer::Width + left];
      for (int x = left; x < right; ++x)
      {
        shade(dst++, w0, w1);
        w0 += b0.dx;
        w1 += b1.dx;
      }
    };
    WalkScanline2(coverage, span);
  }
}
