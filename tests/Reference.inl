// 比較専用。製品ヘッダからは読み込まない。
// PSごとに1つ生成されるラスタライズ処理。Mesh型・VS型に依存しない。
// 入力属性の対応付けはDrawで完了しているので、内部で名前検索は行わない。
/// @brief 初期の全画面走査方式による比較用カーネル。
template <auto Main>
void RasterInitialKernel(const RasterJob& job)
{
  using S = Signature<decltype(Main)>;
  using In = typename S::In;
  using Pixel = typename S::Out;
  auto* const Pixels = static_cast<Pixel*>(job.target.data);
  const auto& region = job.region;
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
    for (int y = region.bounds.y0; y < region.bounds.y1; ++y)
    {
      for (int x = region.bounds.x0; x < region.bounds.x1; ++x)
      {
        // ピクセル中心をNDC座標に変換する（画面のY軸は下向き）。
        const Vec2 Q{2 * (static_cast<float>(x - region.x) + 0.5f) /
                             static_cast<float>(region.width) -
                         1,
                     1 - 2 * (static_cast<float>(y - region.y) + 0.5f) /
                             static_cast<float>(region.height)};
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
        Pixels[static_cast<size_t>(y) * job.target.stride + x] =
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
