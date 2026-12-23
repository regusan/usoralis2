// Shader.inl 内の usoralis::detail から読み込む。
// 4bitサブピクセルの整数カバレッジ。座標の範囲を限定して32bit演算を維持する。
/// @brief 4bitサブピクセル精度の固定小数点座標。
struct FixedPoint
{
  int32_t x, y;
};
/// @brief 整数カバレッジ判定に用いる辺の係数。
struct RasterEdge
{
  int32_t a, b, c;
};  // E(x,y) = a*x+b*y+c（ピクセル中心、バイアス込み）
/// @brief 整数カバレッジ走査の初期化情報。
struct CoverageSetup
{
  RasterBounds box;
  std::array<RasterEdge, 3> edge;
  std::array<FixedPoint, 3> vertices;
};
constexpr int Subpixel = 16;
/// @brief 整数除算の商を負の無限大方向に丸める。
inline int32_t FloorDiv(int32_t n, int32_t d)
{
  const auto Q = n / d, R = n % d;
  return Q - (R < 0);
}
/// @brief 整数除算の商を正の無限大方向に丸める。
inline int32_t CeilDiv(int32_t n, int32_t d)
{
  return -FloorDiv(-n, d);
}
/// @brief 2つの整数の小さい方を返す。
inline int MinInt(int a, int b)
{
  return a < b ? a : b;
}
/// @brief 2つの整数の大きい方を返す。
inline int MaxInt(int a, int b)
{
  return a > b ? a : b;
}
/// @brief 固定小数点座標で符号付き面積の2倍を求める。
inline int32_t FixedEdge(FixedPoint a, FixedPoint b, FixedPoint p)
{
  return (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
}
/// @brief 整数走査用の辺と描画範囲を初期化する。
/// @param screen 画面空間の三角形頂点。
/// @param s 初期化先。
/// @return 整数走査で扱える場合はtrue。
inline bool SetupCoverage(const std::array<Vec2, 3>& screen,
                          RasterBounds bounds, CoverageSetup& s)
{
  std::array<FixedPoint, 3> p;
  for (int i = 0; i < 3; ++i)
  {
    const auto V = screen[i];
    // NaN/Infや範囲外は呼び出し元で従来カーネルへフォールバックする。
    if (!(V.x >= -1024 && V.x <= 1024 && V.y >= -1024 && V.y <= 1024))
    {
      return false;
    }
    const auto Fixed = [](float f)
    {
      return int32_t(f * Subpixel + (f >= 0 ? 0.5f : -0.5f));
    };
    p[i] = {Fixed(V.x), Fixed(V.y)};
  }
  const auto Area = FixedEdge(p[0], p[1], p[2]);
  if (!Area)
  {
    s.box = {0, 0, 0, 0};
    return true;
  }
  // カバレッジだけ巡回方向を揃える。属性順とFlatの基準頂点は変えない。
  if (Area < 0)
  {
    auto v = p[1];
    p[1] = p[2];
    p[2] = v;
  }
  s.vertices = p;
  auto minX = MinInt(p[0].x, MinInt(p[1].x, p[2].x));
  auto maxX = MaxInt(p[0].x, MaxInt(p[1].x, p[2].x));
  auto minY = MinInt(p[0].y, MinInt(p[1].y, p[2].y));
  auto maxY = MaxInt(p[0].y, MaxInt(p[1].y, p[2].y));
  s.box = {MaxInt(bounds.x0, CeilDiv(minX - Subpixel / 2, Subpixel)),
           MinInt(bounds.x1, FloorDiv(maxX - Subpixel / 2, Subpixel) + 1),
           MaxInt(bounds.y0, CeilDiv(minY - Subpixel / 2, Subpixel)),
           MinInt(bounds.y1, FloorDiv(maxY - Subpixel / 2, Subpixel) + 1)};
  for (int i = 0; i < 3; ++i)
  {
    const auto A = p[i], B = p[(i + 1) % 3];
    const auto Dx = B.x - A.x, Dy = B.y - A.y;
    // Yが下向き、正面積のときのTop-Left Rule。
    const bool Inclusive = Dy < 0 || (Dy == 0 && Dx > 0);
    s.edge[i] = {
        -Dy * Subpixel, Dx * Subpixel,
        FixedEdge(A, B, {Subpixel / 2, Subpixel / 2}) - (Inclusive ? 0 : 1)};
  }
  return true;
}
// 分数 n/d の床と剰余を保持。毎行の更新は加算とキャリーだけ。
/// @brief 辺の交点を商と剰余の増分で追跡する。
struct EdgeWalker
{
  int32_t q, r, d, dq, dr;
  /// @brief 辺の初期交点と行ごとの増分を設定する。
  void Init(int32_t n, int32_t step, int32_t divisor)
  {
    d = divisor;
    q = FloorDiv(n, d);
    r = n - q * d;
    dq = FloorDiv(step, d);
    dr = step - dq * d;
  }
  /// @brief 交点を次の行へ進める。
  void Advance()
  {
    q += dq;
    r += dr;
    if (r >= d)
    {
      r -= d;
      ++q;
    }
  }
  /// @brief 交点を切り上げた整数座標を返す。
  int Lower() const
  {
    return q + (r != 0);
  }
  /// @brief 交点を切り下げた整数座標を返す。
  int Upper() const
  {
    return q;
  }
};
// 三角形を頂点のYで分割し、各区間の有効な左右2辺だけを更新する。
/// @brief 左右2辺を走査し、有効な水平スパンを通知する。
/// @param s 初期化済みのカバレッジ情報。
/// @param span 行と左右端を受け取る処理。
template <class Span>
void WalkScanline2(const CoverageSetup& s, Span span)
{
  const auto Box = s.box;
  if (Box.x0 >= Box.x1 || Box.y0 >= Box.y1)
  {
    return;
  }
  const auto& p = s.vertices;
  int lo = MinInt(p[0].y, MinInt(p[1].y, p[2].y));
  int hi = MaxInt(p[0].y, MaxInt(p[1].y, p[2].y));
  int mid = p[0].y + p[1].y + p[2].y - lo - hi;
  auto half = [&](int y0, int y1)
  {
    int begin = MaxInt(Box.y0, CeilDiv(y0 - Subpixel / 2, Subpixel));
    int end = MinInt(Box.y1, CeilDiv(y1 - Subpixel / 2, Subpixel));
    if (begin >= end)
    {
      return;
    }
    // 区間全体にまたがる非水平辺を選択する。
    int li = -1, ri = -1;
    for (int i = 0; i < 3; ++i)
    {
      int a = p[i].y, b = p[(i + 1) % 3].y;
      if (MinInt(a, b) > y0 || MaxInt(a, b) < y1)
      {
        continue;
      }
      if (s.edge[i].a > 0)
      {
        li = i;
      }
      else if (s.edge[i].a < 0)
      {
        ri = i;
      }
    }
    if (li < 0 || ri < 0)
    {
      return;
    }
    const auto L = s.edge[li], R = s.edge[ri];
    EdgeWalker left, right;
    left.Init(-(L.b * begin + L.c), -L.b, L.a);
    right.Init(R.b * begin + R.c, R.b, -R.a);
    for (int y = begin; y < end; ++y)
    {
      int x0 = MaxInt(Box.x0, left.Lower()),
          x1 = MinInt(Box.x1, right.Upper() + 1);
      if (x0 < x1)
      {
        span(y, x0, x1);
      }
      left.Advance();
      right.Advance();
    }
  };
  if (lo < mid)
  {
    half(lo, mid);
  }
  if (mid < hi)
  {
    half(mid, hi);
  }
}

/// @brief 重心座標の平面係数。
struct WeightPlane
{
  float dx, dy, base;
};
/// @brief 辺と面積の逆数から重心座標の平面を生成する。
inline WeightPlane MakeWeightPlane(Vec2 a, Vec2 b, float invArea)
{
  const float Dx = (a.y - b.y) * invArea, Dy = (b.x - a.x) * invArea;
  return {Dx, Dy, (a.x * b.y - a.y * b.x) * invArea};
}
/// @brief NDC深度をD16で比較し、必要なら直ちに更新する。
template <bool Write, bool Default = true>
inline bool TestDepth(uint16_t* depth, float z, uint16_t& value,
                      const DepthOperation& op = {})
{
  // クリップ範囲外と非有限値は書き込まない。
  if (!(z >= -1.0f && z <= 1.0f))
  {
    return false;
  }
  value = static_cast<uint16_t>((z + 1.0f) * 32767.5f + 0.5f);
  if constexpr (Default)
  {
    if (value >= *depth)
    {
      return false;
    }
  }
  else if (!op.compare(depth, value))
  {
    return false;
  }
  if constexpr (Write)
  {
    if (Default || op.write)
    {
      *depth = value;
    }
  }
  return true;
}

/// @brief LESS比較と即時書き込みを行う。
inline bool TestDepth(uint16_t* depth, float z)
{
  uint16_t value = 0;
  return TestDepth<true>(depth, z, value);
}

/// @brief 破棄可能なPSでは、色が得られてから深度も更新する。
template <class R>
void StorePixel(typename PixelOutput<R>::Pixel& dst, uint16_t* depth,
                uint16_t depthValue, R&& result)
{
  if constexpr (PixelOutput<R>::MayDiscard)
  {
    if (result)
    {
      if (depth)
      {
        *depth = depthValue;
      }
      dst = std::move(*result);
    }
  }
  else
  {
    dst = std::forward<R>(result);
  }
}

// 属性の平面を頂点2を原点として保持する。
// Perspective属性は a/w、NoPerspective属性は a を線形量として扱う。
// Flat属性は基準頂点の値のみ保持し、勾配・増分更新を生成しない。
/// @brief 属性ごとの基準値と画面空間勾配を保持する。
template <class T>
struct AttributePlanes
{
  T base{}, dx{}, dy{};
};

/// @brief 3頂点の属性から増分補間用の平面を生成する。
template <class T>
AttributePlanes<T> MakeAttributePlanes(const std::array<T, 3>& values,
                                       const std::array<float, 3>& invW,
                                       WeightPlane b0, WeightPlane b1)
{
  AttributePlanes<T> planes;
  Fields<T>(
      [&]<auto M, Interpolation Mode>(std::string_view)
      {
        if constexpr (Mode == Flat)
        {
          planes.base.*M = values[0].*M;
        }
        else
        {
          using A = MemberType<T, M>;
          static_assert(
              Interpolatable<A> &&
                  requires(A a, A b, float w) {
                    { a + b } -> std::convertible_to<A>;
                    { a * w } -> std::convertible_to<A>;
                  },
              "Non-Flat varying must support addition and scalar "
              "multiplication");
          // operator- や operator+= を要求せず、従来の + と * だけを使う。
          const A A0 = [&]
          {
            if constexpr (Mode == Perspective)
            {
              return A((values[0].*M) * invW[0]);
            }
            else
            {
              return values[0].*M;
            }
          }();
          const A A1 = [&]
          {
            if constexpr (Mode == Perspective)
            {
              return A((values[1].*M) * invW[1]);
            }
            else
            {
              return values[1].*M;
            }
          }();
          const A A2 = [&]
          {
            if constexpr (Mode == Perspective)
            {
              return A((values[2].*M) * invW[2]);
            }
            else
            {
              return values[2].*M;
            }
          }();
          planes.base.*M = A2;
          const A D0 = A0 + A2 * (-1.0f);
          const A D1 = A1 + A2 * (-1.0f);
          planes.dx.*M = D0 * b0.dx + D1 * b1.dx;
          planes.dy.*M = D0 * b0.dy + D1 * b1.dy;
        }
      });
  return planes;
}

/// @brief スパン先頭の補間属性を初期化する。
template <class T>
T StartAttributes(const AttributePlanes<T>& planes, float x, float y)
{
  T value{};
  Fields<T>(
      [&]<auto M, Interpolation Mode>(std::string_view)
      {
        if constexpr (Mode == Flat)
        {
          value.*M = planes.base.*M;
        }
        else
        {
          value.*M = planes.base.*M + (planes.dx.*M) * x + (planes.dy.*M) * y;
        }
      });
  return value;
}

/// @brief 非Flat属性を次のピクセルへ増分更新する。
template <class T>
void AdvanceAttributes(T& value, const T& dx)
{
  Fields<T>(
      [&]<auto M, Interpolation Mode>(std::string_view)
      {
        if constexpr (Mode != Flat)
        {
          value.*M = value.*M + dx.*M;
        }
      });
}

/// @brief 勾配を要求したフィールドのみ、PSを呼ぶ直前に微分を付ける。
template <class In, class Raw>
In ResolveInputs(const Raw& raw, const AttributePlanes<Raw>& planes,
                 float reciprocal, float qDx, float qDy)
{
  In result{};
  PairedFields<In, Raw>(
      [&]<auto M, auto R, Interpolation Mode>()
      {
        const auto& a = raw.*R;
        if constexpr (VaryingType<MemberType<In, M>>::HasGradient)
        {
          auto& g = result.*M;
          if constexpr (Mode == Perspective)
          {
            // a = varying/w, q = 1/w。商の微分に、値と同じ1/qを使う。
            g.value = a * reciprocal;
            g.dx = (planes.dx.*R + g.value * (-qDx)) * reciprocal;
            g.dy = (planes.dy.*R + g.value * (-qDy)) * reciprocal;
          }
          else if constexpr (Mode == NoPerspective)
          {
            g = {a, planes.dx.*R, planes.dy.*R};
          }
          else
          {
            g = {a, {}, {}};
          }
        }
        else if constexpr (Mode == Perspective)
        {
          result.*M = a * reciprocal;
        }
        else
        {
          result.*M = a;
        }
      });
  return result;
}

// 比較用の従来カーネル（1三角形）と同じ補間・シェーダーを用いるフォールバック。
/// @brief 整数走査の対象外となる三角形を従来方式で描画する。
template <auto Main, bool Default = true, class In, class U>
void RasterLegacyTriangle(const RasterJob& job, const std::array<Vec2, 3>& p,
                          const std::array<float, 3>& invW,
                          const std::array<float, 3>& ndcZ,
                          const std::array<In, 3>& values, const U& uniform)
{
  const float Area = Edge(p[0], p[1], p[2]);
  if (Area == 0)
  {
    return;
  }
  using Output = PixelOutput<typename Signature<decltype(Main)>::Out>;
  using Pixel = typename Output::Pixel;
  auto* const Pixels = static_cast<Pixel*>(job.target.data);
  const auto& region = job.region;
  const bool Write = Default || job.depthOperation.write;
  using PixelIn = typename Signature<decltype(Main)>::In;
  auto resolve = [&]
  {
    if constexpr (std::is_same_v<PixelIn, In>)
    {
      // 勾配不要のシェーダーは従来どおり、重心座標だけで補間する。
      return [&](Vec4 b)
      {
        Vec4 corrected = b;
        if constexpr (HasPerspective<In>())
        {
          const float W = b.x * invW[0] + b.y * invW[1] + b.z * invW[2];
          corrected = {b.x * invW[0] / W, b.y * invW[1] / W, b.z * invW[2] / W,
                       0};
        }
        return Interpolate(values, b, corrected);
      };
    }
    else
    {
      // 浮動小数点経路の重心座標はNDC基準。偏微分だけ画面の右・下1px単位へ変換する。
      const auto ScreenWeight = [&](Vec2 a, Vec2 b)
      {
        auto w = MakeWeightPlane(a, b, 1.0f / Area);
        w.dx *= 2.0f / static_cast<float>(region.width);
        w.dy *= -2.0f / static_cast<float>(region.height);
        return w;
      };
      const auto B0 = ScreenWeight(p[1], p[2]), B1 = ScreenWeight(p[2], p[0]);
      const auto Planes = MakeAttributePlanes(values, invW, B0, B1);
      const float QDx =
          (invW[0] - invW[2]) * B0.dx + (invW[1] - invW[2]) * B1.dx;
      const float QDy =
          (invW[0] - invW[2]) * B0.dy + (invW[1] - invW[2]) * B1.dy;
      return [&, Planes, QDx, QDy](Vec4 b)
      {
        const Vec4 Numerator{b.x * invW[0], b.y * invW[1], b.z * invW[2], 0};
        const float Reciprocal =
            HasPerspective<In>()
                ? 1.0f / (Numerator.x + Numerator.y + Numerator.z)
                : 1.0f;
        return ResolveInputs<PixelIn>(Interpolate(values, b, Numerator), Planes,
                                      Reciprocal, QDx, QDy);
      };
    }
  }();
  for (int y = region.bounds.y0; y < region.bounds.y1; ++y)
  {
    const auto Row = static_cast<size_t>(y);
    auto* const DstRow = Pixels + Row * job.target.stride;
    auto* const DepthRow =
        job.depth ? job.depth->pixels.data() + Row * job.depth->stride
                  : nullptr;
    for (int x = region.bounds.x0; x < region.bounds.x1; ++x)
    {
      const Vec2 Q{2 * (static_cast<float>(x - region.x) + 0.5f) /
                           static_cast<float>(region.width) -
                       1,
                   1 - 2 * (static_cast<float>(y - region.y) + 0.5f) /
                           static_cast<float>(region.height)};
      Vec4 b{Edge(p[1], p[2], Q) / Area, Edge(p[2], p[0], Q) / Area,
             Edge(p[0], p[1], Q) / Area, 0};
      if (b.x < 0 || b.y < 0 || b.z < 0)
      {
        continue;
      }
      uint16_t depthValue = 0;
      if (DepthRow &&
          !TestDepth<!Output::MayDiscard, Default>(
              DepthRow + x, b.x * ndcZ[0] + b.y * ndcZ[1] + b.z * ndcZ[2],
              depthValue, job.depthOperation))
      {
        continue;
      }
      StorePixel(DstRow[x], Write && DepthRow ? DepthRow + x : nullptr,
                 depthValue, Main(resolve(b), uniform));
    }
  }
}
/// @brief クリップ座標と元の三角形に対する重み。
struct DepthClipVertex
{
  Vec4 position;
  Vec3 weights;
};

/// @brief 同次空間の近面または遠面で凸多角形を切り取る。
template <bool Near>
size_t ClipDepthPlane(std::span<const DepthClipVertex> input,
                      std::span<DepthClipVertex> output)
{
  const auto Distance = [](Vec4 p)
  {
    return Near ? p.w + p.z : p.w - p.z;
  };
  size_t count = 0;
  for (size_t i = 0; i < input.size(); ++i)
  {
    const auto& a = input[i];
    const auto& b = input[(i + 1) % input.size()];
    const float Da = Distance(a.position), Db = Distance(b.position);
    // 面上の頂点はそのまま使い、同じ頂点を二重に追加しない。
    const bool Keep = Da >= 0;
    const bool Crosses = (Da < 0 && Db > 0) || (Da > 0 && Db < 0);
    // 丸めで退化した入力でも作業配列の容量を越えない。
    if (output.size() - count <
        static_cast<size_t>(Keep) + static_cast<size_t>(Crosses))
    {
      return 0;
    }
    if (Keep)
    {
      output[count++] = a;
    }
    if (Crosses)
    {
      const float T = Da / (Da - Db);
      auto position = a.position + (b.position - a.position) * T;
      position.z = Near ? -position.w : position.w;
      output[count++] = {position, a.weights + (b.weights - a.weights) * T};
    }
  }
  return count;
}

/// @brief 投影済み三角形を標準の画素シェーダーで描画する。
template <auto Main, bool Default, class In, class U>
void RasterProjectedPixels(const RasterJob& job, const std::array<Vec2, 3>& p,
                           const std::array<Vec2, 3>& screen,
                           const std::array<float, 3>& invW,
                           const std::array<float, 3>& ndcZ,
                           const std::array<In, 3>& values, const U& uniform)
{
  CoverageSetup coverage;
  if (!SetupCoverage(screen, job.region.bounds, coverage))
  {
    RasterLegacyTriangle<Main, Default>(job, p, invW, ndcZ, values, uniform);
    return;
  }
  if (coverage.box.x0 >= coverage.box.x1 || coverage.box.y0 >= coverage.box.y1)
  {
    return;
  }
  const float Area = Edge(screen[0], screen[1], screen[2]);
  if (Area == 0)
  {
    return;
  }
  const float InvArea = 1.0f / Area;
  const auto B0 = MakeWeightPlane(screen[1], screen[2], InvArea);
  const auto B1 = MakeWeightPlane(screen[2], screen[0], InvArea);
  const auto Planes = MakeAttributePlanes(values, invW, B0, B1);
  // 1/w の平面も三角形単位で生成する。Perspectiveがない場合は消える。
  float invWDx = 0, invWDy = 0;
  if constexpr (HasPerspective<In>())
  {
    invWDx = (invW[0] - invW[2]) * B0.dx + (invW[1] - invW[2]) * B1.dx;
    invWDy = (invW[0] - invW[2]) * B0.dy + (invW[1] - invW[2]) * B1.dy;
  }
  const float ZDx = (ndcZ[0] - ndcZ[2]) * B0.dx + (ndcZ[1] - ndcZ[2]) * B1.dx;
  const float ZDy = (ndcZ[0] - ndcZ[2]) * B0.dy + (ndcZ[1] - ndcZ[2]) * B1.dy;
  using Output = PixelOutput<typename Signature<decltype(Main)>::Out>;
  using Pixel = typename Output::Pixel;
  auto* const Pixels = static_cast<Pixel*>(job.target.data);
  auto span = [&](int y, int left, int right)
  {
    // 毎行、頂点2を原点として初期化し、行をまたぐ累積誤差を避ける。
    const float Py = static_cast<float>(y) + 0.5f - screen[2].y,
                Px = static_cast<float>(left) + 0.5f - screen[2].x;
    auto value = StartAttributes(Planes, Px, Py);
    const auto Dx = Planes.dx;
    const auto Row = static_cast<size_t>(y);
    auto* dst = Pixels + Row * job.target.stride + left;
    auto* depth =
        job.depth ? job.depth->pixels.data() + Row * job.depth->stride + left
                  : nullptr;
    float z = ndcZ[2] + ZDx * Px + ZDy * Py;
    auto pass = [&](uint16_t& depthValue)
    {
      if (!depth)
      {
        return true;
      }
      const bool Passed = TestDepth<!Output::MayDiscard, Default>(
          depth++, z, depthValue, job.depthOperation);
      z += ZDx;
      return Passed;
    };
    const bool Write = Default || job.depthOperation.write;
    auto shade = [&](auto input)
    {
      auto* const SampleDepth = Write ? depth : nullptr;
      uint16_t depthValue = 0;
      if (pass(depthValue))
      {
        StorePixel(*dst, SampleDepth, depthValue, Main(input(), uniform));
      }
    };
    if constexpr (HasPerspective<In>())
    {
      float denominator = invW[2] + invWDx * Px + invWDy * Py;
      const float Step = invWDx;
      for (int x = left; x < right; ++x)
      {
        shade(
            [&]
            {
              return ResolveInputs<typename Signature<decltype(Main)>::In>(
                  value, Planes, 1.0f / denominator, invWDx, invWDy);
            });
        ++dst;
        AdvanceAttributes(value, Dx);
        denominator += Step;
      }
    }
    else
    {
      for (int x = left; x < right; ++x)
      {
        shade(
            [&]() -> decltype(auto)
            {
              using PixelIn = typename Signature<decltype(Main)>::In;
              if constexpr (std::is_same_v<PixelIn, In>)
              {
                return (value);
              }
              else
              {
                return ResolveInputs<PixelIn>(value, Planes, 1.0f, 0.0f, 0.0f);
              }
            });
        ++dst;
        AdvanceAttributes(value, Dx);
      }
    }
  };
  WalkScanline2(coverage, span);
}

/// @brief 同次深度範囲内の三角形を描画する。
template <auto Main, bool Default, class In, class U>
void RasterTriangle(const RasterJob& job, const std::array<Vec4, 3>& clip,
                    const std::array<In, 3>& values, const U& uniform)
{
  std::array<Vec2, 3> p, screen;
  std::array<float, 3> invW, ndcZ;
  for (int i = 0; i < 3; ++i)
  {
    const auto C = clip[i];
    if (!(C.w > 0 && C.w <= 3.402823466e38f))
    {
      return;
    }
    invW[i] = 1.0f / C.w;
    ndcZ[i] = C.z * invW[i];
    p[i] = {C.x * invW[i], C.y * invW[i]};
    screen[i] = {
        static_cast<float>(job.region.x) +
            (p[i].x + 1) * (static_cast<float>(job.region.width) * 0.5f),
        static_cast<float>(job.region.y) +
            (1 - p[i].y) * (static_cast<float>(job.region.height) * 0.5f)};
    if (!(screen[i].x >= -3.402823466e38f && screen[i].x <= 3.402823466e38f &&
          screen[i].y >= -3.402823466e38f && screen[i].y <= 3.402823466e38f))
    {
      return;
    }
  }
  using S = Signature<decltype(Main)>;
  if constexpr (S::IsTriangle)
  {
    // 独自経路では走査線・属性平面・D16処理を作らない。
    const float Area = Edge(screen[0], screen[1], screen[2]);
    if (Area == 0 || !std::isfinite(Area))
    {
      return;
    }
    const auto& bounds = job.region.bounds;
    auto outside = [](float a, float b, float c, int begin, int end)
    {
      return std::max({a, b, c}) < begin || std::min({a, b, c}) >= end;
    };
    if (outside(screen[0].x, screen[1].x, screen[2].x, bounds.x0, bounds.x1) ||
        outside(screen[0].y, screen[1].y, screen[2].y, bounds.y0, bounds.y1))
    {
      return;
    }
    using Pixel = typename S::Pixel;
    const ScreenTriangle<typename S::In> Tri{screen, invW, ndcZ, values};
    const RasterContext<Pixel, U> Context{
        {{static_cast<Pixel*>(job.target.data), job.target.size},
         job.target.width,
         job.target.height,
         job.target.stride},
        job.depth,
        bounds,
        job.depthState,
        uniform};
    Main(Tri, Context);
  }
  else
  {
    RasterProjectedPixels<Main, Default>(job, p, screen, invW, ndcZ, values,
                                         uniform);
  }
}

/// @brief 近遠面を横切る三角形を切り取り、残った多角形を描画する。
template <auto Main, bool Default, class In, class U>
void RasterDepthClipped(const RasterJob& job, const std::array<Vec4, 3>& clip,
                        const std::array<In, 3>& values, const U& uniform,
                        bool clipNear, bool clipFar)
{
  const DepthClipVertex Triangle[] = {
      {clip[0], {1, 0, 0}}, {clip[1], {0, 1, 0}}, {clip[2], {0, 0, 1}}};
  // 1面あたり最大1頂点増えるため、3 → 4 → 5 頂点。
  std::array<DepthClipVertex, 4> nearPolygon;
  std::array<DepthClipVertex, 5> farPolygon;
  std::span<const DepthClipVertex> polygon = Triangle;
  if (clipNear)
  {
    const auto Count = ClipDepthPlane<true>(polygon, nearPolygon);
    polygon = std::span(nearPolygon).first(Count);
  }
  if (clipFar)
  {
    const auto Count = ClipDepthPlane<false>(polygon, farPolygon);
    polygon = std::span(farPolygon).first(Count);
  }
  if (polygon.size() < 3)
  {
    return;
  }

  std::array<In, 5> attributes;
  for (size_t i = 0; i < polygon.size(); ++i)
  {
    const auto& v = polygon[i];
    const float W = v.position.w;
    if (!(W > 0 && W <= 3.402823466e38f))
    {
      return;
    }
    // 最後に画面空間の重みに変換する。片方の面だけではw=0を含みうる。
    const Vec4 Screen{v.weights.x * clip[0].w / W, v.weights.y * clip[1].w / W,
                      v.weights.z * clip[2].w / W, 0};
    attributes[i] = Interpolate(values, Screen, {v.weights, 0});
  }
  for (size_t i = 1; i + 1 < polygon.size(); ++i)
  {
    const std::array<Vec4, 3> P{polygon[0].position, polygon[i].position,
                                polygon[i + 1].position};
    const std::array<In, 3> V{attributes[0], attributes[i], attributes[i + 1]};
    RasterTriangle<Main, Default>(job, P, V, uniform);
  }
}

/// @brief 近遠面を処理してから走査線と属性増分補間で描画する。
template <auto Main, bool Default>
void RasterDepthKernel(const RasterJob& job)
{
  using S = Signature<decltype(Main)>;
  using In = typename PixelVaryings<typename S::In>::Type;
  const auto& uniform = *static_cast<const typename S::Uniform*>(job.uniform);
  for (size_t t = 0; t < job.indices.size(); t += 3)
  {
    std::array<Vec4, 3> clip;
    std::array<In, 3> values;
    unsigned nearInside = 0, farInside = 0;
    for (int i = 0; i < 3; ++i)
    {
      const auto V = job.indices[t + i];
      clip[i] = Load<Vec4>(job.position, V);
      nearInside += clip[i].z >= -clip[i].w;
      farInside += clip[i].z <= clip[i].w;
      values[i] = Gather<In>(job.varying, V);
    }
    if (nearInside == 3 && farInside == 3)
    {
      RasterTriangle<Main, Default>(job, clip, values, uniform);
    }
    else if (nearInside && farInside)
    {
      RasterDepthClipped<Main, Default>(job, clip, values, uniform,
                                        nearInside != 3, farInside != 3);
    }
  }
}

/// @brief 非既定の深度モードの選択を画素ループの外で行う。
template <auto Main>
void RasterKernel(const RasterJob& job)
{
  if (job.depthOperation.compare)
  {
    RasterDepthKernel<Main, false>(job);
  }
  else
  {
    RasterDepthKernel<Main, true>(job);
  }
}
