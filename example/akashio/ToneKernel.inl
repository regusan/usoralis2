// 32 画素の SoA ブロック。型・SIMD幅だけ変え、比較する数式は共通にする。
__attribute__((target(AK_TARGET), noinline, optimize("fp-contract=off")))
static void AK_KERNEL(const ToneBlock& block, Color* dst)
{
  using S = AK_ELEM;
  using Q = S __attribute__((vector_size(AK_BYTES)));
  constexpr int lanes = sizeof(Q) / sizeof(S);
  using F = float __attribute__((vector_size(4 * lanes)));
  const Q zero{}, one = zero + S(1);
  for (int n = 0; n < 32; n += lanes)
  {
    F source[3];
    for (int c = 0; c < 3; ++c)
      std::memcpy(&source[c], block.rgb[c] + n, sizeof(F));
    if constexpr (sizeof(S) == 2)
    {
      // HDR の二乗と微小・特殊値を安全に扱う。通常の放射輝度は非負。
      bool slow = false;
      for (int j = 0; j < lanes; ++j)
        for (int c = 0; c < 3; ++c)
          if (!(source[c][j] >= 0.f && source[c][j] <= 64.f)) slow = true;
      if (slow)
      {
        for (int j = 0; j < lanes; ++j)
          dst[n+j] = ToneOne(block, n+j);
        continue;
      }
    }
    Q v[3];
    for (int c = 0; c < 3; ++c)
      v[c] = __builtin_convertvector(source[c], Q) * S(.732f);
    Q lum = v[0]*S(.2126f) + v[1]*S(.7152f) + v[2]*S(.0722f);
    Q d = (lum-S(.7f))*S(.24f);
    d = ((d<zero)?zero:((d>one)?one:d))*S(.64f);
    for (int c = 0; c < 3; ++c)
    {
      Q q = v[c]+(lum-v[c])*d;
      q = q<zero?zero:q;
      Q t = q*(S(2.51f)*q+S(.03f))/(q*(S(2.43f)*q+S(.59f))+S(.14f));
      t = (t<zero)?zero:((t>one)?one:t);
      source[c] = __builtin_convertvector(t,F);
    }
    for (int j = 0; j < lanes; ++j)
      dst[n+j] = rgb8({ak::displayEncode(source[0][j]),
                       ak::displayEncode(source[1][j]),
                       ak::displayEncode(source[2][j])});
  }
}
#undef AK_TARGET
#undef AK_KERNEL
#undef AK_ELEM
#undef AK_BYTES
