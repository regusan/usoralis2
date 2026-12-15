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
      const auto V = job.indices[t + i];
      const auto Clip = Load<Vec4>(job.position, V);
      // 透視除算でクリップ座標をNDCへ変換する。クリッピングは未実装。
      invW[i] = 1.0f / Clip.w;
      p[i] = {Clip.x * invW[i], Clip.y * invW[i]};
      // VSの全出力ではなく、PSが要求する属性だけ読み出す。
      values[i] = Gather<In>(job.varying, V);
    }
    // 符号付き面積が0の退化三角形は描画しない。
    const float Area = Edge(p[0], p[1], p[2]);
    if (Area == 0)
    {
      continue;
    }
    // 最小実装なので画面全体を走査する
    for (int y = 0; y < FramebufferView::Height; ++y)
    {
      for (int x = 0; x < FramebufferView::Width; ++x)
      {
        // ピクセル中心をNDC座標に変換する（画面のY軸は下向き）。
        const Vec2 Q{
            2 * (static_cast<float>(x) + 0.5f) / FramebufferView::Width - 1,
            1 - 2 * (static_cast<float>(y) + 0.5f) / FramebufferView::Height};
        // 各対辺の面積比から画面空間の重心座標を求める。
        Vec4 b{Edge(p[1], p[2], Q) / Area, Edge(p[2], p[0], Q) / Area,
               Edge(p[0], p[1], Q) / Area, 0};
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
          const float W = b.x * invW[0] + b.y * invW[1] + b.z * invW[2];
          corrected = {b.x * invW[0] / W, b.y * invW[1] / W, b.z * invW[2] / W,
                       0};
        }
        // PixelInを補間で生成し、PSを実行してRGBを書き込む。深度テストは未実装。
        job.target.pixels[y * FramebufferView::Width + x] =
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
  const auto Box = s.box;
  if (Box.x0 >= Box.x1 || Box.y0 >= Box.y1)
  {
    return;
  }
  std::array<EdgeWalker, 3> walkers{};
  std::array<int32_t, 3> row{};
  for (int i = 0; i < 3; ++i)
  {
    const auto E = s.edge[i];
    row[i] = E.b * Box.y0 + E.c;
    if (E.a > 0)
    {
      walkers[i].Init(-row[i], -E.b, E.a);
    }
    else if (E.a < 0)
    {
      walkers[i].Init(row[i], E.b, -E.a);
    }
  }
  for (int y = Box.y0; y < Box.y1; ++y)
  {
    int left = Box.x0, right = Box.x1;
    bool valid = true;
    for (int i = 0; i < 3; ++i)
    {
      const auto E = s.edge[i];
      if (E.a > 0)
      {
        left = MaxInt(left, walkers[i].Lower());
        walkers[i].Advance();
      }
      else if (E.a < 0)
      {
        right = MinInt(right, walkers[i].Upper() + 1);
        walkers[i].Advance();
      }
      else
      {
        valid &= row[i] >= 0;
        row[i] += E.b;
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
      const auto V = job.indices[t + i];
      const auto Clip = Load<Vec4>(job.position, V);
      // 実験版では正の有限wのみ対応。近面クリッピングは未実装。
      if (!(Clip.w > 0 && Clip.w <= 3.402823466e38f))
      {
        valid = false;
        break;
      }
      invW[i] = 1.0f / Clip.w;
      p[i] = {Clip.x * invW[i], Clip.y * invW[i]};
      screen[i] = {(p[i].x + 1) * (FramebufferView::Width * 0.5f),
                   (1 - p[i].y) * (FramebufferView::Height * 0.5f)};
      // 非有限座標は描画しない。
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
    const float Area = Edge(screen[0], screen[1], screen[2]);
    if (Area == 0)
    {
      continue;
    }
    const float InvArea = 1.0f / Area;
    const auto B0 = MakeWeightPlane(screen[1], screen[2], InvArea);
    const auto B1 = MakeWeightPlane(screen[2], screen[0], InvArea);
    auto shade = [&](Color* dst, float w0, float w1)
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
      auto* dst = &job.target.pixels[y * FramebufferView::Width + left];
      for (int x = left; x < right; ++x)
      {
        shade(dst++, w0, w1);
        w0 += B0.dx;
        w1 += B1.dx;
      }
    };
    WalkScanline(coverage, span);
  }
}
