// 比較専用。製品ヘッダからは読み込まない。
// PSごとに1つ生成されるラスタライズ処理。Mesh型・VS型に依存しない。
// 入力属性の対応付けはDrawで完了しているので、内部で名前検索は行わない。
/// @brief 初期の全画面走査方式による比較用カーネル。
template <auto Main>
void RasterInitialKernel(const RasterJob& job)
{
  using S = Signature<decltype(Main)>;
  using In = typename S::In;
  const auto& uniform = *static_cast<const typename S::Uniform*>(job.uniform);
  // インデックス3個を1三角形として処理する。
  for (size_t t = 0; t < job.indices.size(); t += 3)
  {
    // 三角形単位の準備: NDC座標、1/w、PSが必要とする頂点属性。
    std::array<Vec2, 3> p;
    std::array<float, 3> invW;
    std::array<In, 3> values;
    for (size_t i = 0; i < 3; ++i)
    {
      const auto v = job.indices[t + i];
      const auto clip = Load<Vec4>(job.position, v);
      // 透視除算でクリップ座標をNDCへ変換する。クリッピングは未実装。
      invW[i] = 1.0f / clip.w;
      p[i] = {clip.x * invW[i], clip.y * invW[i]};
      // VSの全出力ではなく、PSが要求する属性だけ読み出す。
      values[i] = Gather<In>(job.varying, v);
    }
    // 符号付き面積が0の退化三角形は描画しない。
    const float area = Edge(p[0], p[1], p[2]);
    if (area == 0)
    {
      continue;
    }
    // 最小実装なので画面全体を走査する
    for (int y = 0; y < Framebuffer::Height; ++y)
    {
      for (int x = 0; x < Framebuffer::Width; ++x)
      {
        // ピクセル中心をNDC座標に変換する（画面のY軸は下向き）。
        const Vec2 q{2 * (static_cast<float>(x) + 0.5f) / Framebuffer::Width - 1,
                     1 - 2 * (static_cast<float>(y) + 0.5f) / Framebuffer::Height};
        // 各対辺の面積比から画面空間の重心座標を求める。
        Vec4 b{Edge(p[1], p[2], q) / area, Edge(p[2], p[0], q) / area,
               Edge(p[0], p[1], q) / area, 0};
        // 重心座標のいずれかが負なら三角形の外側。
        if (b.x < 0 || b.y < 0 || b.z < 0)
        {
          continue;
        }
        Vec4 corrected = b;
        // Perspective属性がなければ、透視補正コード自体を生成しない。
        if constexpr (HasPerspective<In>())
        {
          // 各重心座標を1/wで重み付けし、合計で正規化する。
          const float w = b.x * invW[0] + b.y * invW[1] + b.z * invW[2];
          corrected = {b.x * invW[0] / w, b.y * invW[1] / w, b.z * invW[2] / w,
                       0};
        }
        // PixelInを補間で生成し、PSを実行してRGBを書き込む。深度テストは未実装。
        job.target.pixels[y * Framebuffer::Width + x] =
            Main(Interpolate(values, b, corrected), uniform);
      }
    }
  }
}

// 各辺の制約 x>=ceil(...) / x<=floor(...) を行単位で交差させる。
// 水平辺は行の可否だけ判定する。ピクセル単位の内外判定はない。
/// @brief 3辺の制約を用いる比較用スパン走査。
template <class Span>
void WalkScanline(const CoverageSetup& s, Span span)
{
  const auto box = s.box;
  if (box.x0 >= box.x1 || box.y0 >= box.y1)
  {
    return;
  }
  std::array<EdgeWalker, 3> walkers{};
  std::array<int32_t, 3> row{};
  for (int i = 0; i < 3; ++i)
  {
    const auto e = s.edge[i];
    row[i] = e.b * box.y0 + e.c;
    if (e.a > 0)
    {
      walkers[i].Init(-row[i], -e.b, e.a);
    }
    else if (e.a < 0)
    {
      walkers[i].Init(row[i], e.b, -e.a);
    }
  }
  for (int y = box.y0; y < box.y1; ++y)
  {
    int left = box.x0, right = box.x1;
    bool valid = true;
    for (int i = 0; i < 3; ++i)
    {
      const auto e = s.edge[i];
      if (e.a > 0)
      {
        left = MaxInt(left, walkers[i].Lower());
        walkers[i].Advance();
      }
      else if (e.a < 0)
      {
        right = MinInt(right, walkers[i].Upper() + 1);
        walkers[i].Advance();
      }
      else
      {
        valid &= row[i] >= 0;
        row[i] += e.b;
      }
    }
    if (valid && left < right)
    {
      span(y, left, right);
    }
  }
}

// スパン内では重心座標を増分更新し、透視補正は正確な逆数1回で共有する。
/// @brief 3辺走査と重心座標増分更新の比較用カーネル。
template <auto Main>
void RasterThreeEdgeKernel(const RasterJob& job)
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
      // 実験版では正の有限wのみ対応。近面クリッピングは未実装。
      if (!(clip.w > 0 && clip.w <= 3.402823466e38f))
      {
        valid = false;
        break;
      }
      invW[i] = 1.0f / clip.w;
      p[i] = {clip.x * invW[i], clip.y * invW[i]};
      screen[i] = {(p[i].x + 1) * (Framebuffer::Width * 0.5f),
                   (1 - p[i].y) * (Framebuffer::Height * 0.5f)};
      // 非有限座標は描画しない。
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
    WalkScanline(coverage, span);
  }
}
