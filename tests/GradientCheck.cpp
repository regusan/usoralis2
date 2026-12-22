#include <usoralis/Renderer.hpp>

#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>

using namespace usoralis;

namespace
{
struct Empty
{
};
struct Vertex
{
  Vec4 clipPosition;
  Vec2 uv;
  float light;
  unsigned tag;
  float weight;
};

// 宣言順がVSと異なり、Flat整数と通常属性・複数の勾配が混在してよい。
struct Input
{
  USORALIS_INTERPOLATION(Flat) Gradient<unsigned> tag;
  USORALIS_INTERPOLATION(NoPerspective) Gradient<float> light;
  Gradient<Vec2> uv;
  float weight;
};
struct Plain
{
  USORALIS_INTERPOLATION(Flat) unsigned tag;
  USORALIS_INTERPOLATION(NoPerspective) float light;
  Vec2 uv;
  float weight;
};
struct Wrong
{
  Gradient<float> uv;
};

template <class T>
T Identity(const T& v, const Empty&)
{
  return v;
}

void Require(bool ok)
{
  if (!ok)
  {
    std::abort();
  }
}

void Near(float actual, double expected)
{
  if (!(std::abs(actual - expected) < 2e-5))
  {
    std::fprintf(stderr, "gradient mismatch: actual %.9g, expected %.9g\n",
                 actual, expected);
    std::abort();
  }
}

// 左と上が画面外。wideで浮動小数点経路を通し、近面・遠面も個別にまたぐ。
void Check(bool wide, int clipSide)
{
  constexpr int Side = 16;
  const double X0 = wide ? -1032 : -4, Y0 = -2, W = wide ? 2112 : 24, H = 20;
  const double Xs[] = {X0, X0 + W, X0}, Ys[] = {Y0, Y0, Y0 + H};
  constexpr float Ws[] = {1, 2, 4};
  constexpr Vec2 Uvs[] = {{0.125f, 0.25f}, {1, 0.5f}, {0.25f, 1}};
  constexpr float Lights[] = {-1, 2, 4};
  constexpr unsigned Tags[] = {5, 8, 13};
  Vec4 clips[3];
  for (int i = 0; i < 3; ++i)
  {
    clips[i] = {float(Xs[i] * 2 / Side - 1) * Ws[i],
                float(1 - Ys[i] * 2 / Side) * Ws[i],
                i == 2 ? static_cast<float>(clipSide) * 1.75f * Ws[i] : 0.0f,
                Ws[i]};
  }
  const Stream Streams[] = {SoA("uv", Uvs), SoA("tag", Tags),
                            SoA("clipPosition", clips), SoA("light", Lights),
                            SoA("weight", Lights)};
  const uint16_t Indices[] = {0, 1, 2};
  const Mesh Mesh{Streams, Indices, std::size(clips)};
  const Empty Uniform{};
  const auto Vs = MakeVertexShader<Identity<Vertex>>()(Uniform);
  const auto Ps = MakePixelShader<Identity<Input>>()(Uniform);
  const auto Ordinary = MakePixelShader<Identity<Plain>>()(Uniform);
  Pipeline pipeline, control, wrong;
  MeshBinding binding, controlBinding;
  Require(PreparePipeline(pipeline, Vs, Ps) == DrawResult::Success);
  Require(PreparePipeline(control, Vs, Ordinary) == DrawResult::Success);
  Require(
      PreparePipeline(wrong, Vs, MakePixelShader<Identity<Wrong>>()(Uniform)) ==
      DrawResult::InvalidAttribute);
  Require(pipeline.RequiredBytes() == control.RequiredBytes());
  Require(BindMesh(binding, pipeline, Mesh) == DrawResult::Success);
  Require(BindMesh(controlBinding, control, Mesh) == DrawResult::Success);
  RenderStorage<4096, alignof(std::max_align_t)> storage;
  auto ctx = storage.Context();
  std::array<Input, Side * Side> pixels{};
  std::array<Plain, Side * Side> plain{};
  Require(Draw(ctx, pipeline, binding, Vs, Ps,
               BufferView{pixels, Side, Side, Side}) == DrawResult::Success);
  Require(Draw(ctx, control, controlBinding, Vs, Ordinary,
               BufferView{plain, Side, Side, Side}) == DrawResult::Success);

  // 画面座標で直接求めた倍精度の真値。微分は独立な中心差分を参照にする。
  auto value = [&](double x, double y, int channel)
  {
    const double B1 = (x - X0) / W, B2 = (y - Y0) / H;
    const double B[] = {1 - B1 - B2, B1, B2};
    double a = 0, q = 0;
    for (int i = 0; i < 3; ++i)
    {
      a += B[i] * Uvs[i][channel] / Ws[i];
      q += B[i] / Ws[i];
    }
    return a / q;
  };
  size_t count = 0;
  constexpr double Step = 1e-4;
  for (int y = 0; y < Side; ++y)
  {
    for (int x = 0; x < Side; ++x)
    {
      const auto& g = pixels[y * Side + x];
      const auto& o = plain[y * Side + x];
      Require(g.tag.value == o.tag);
      if (!o.tag)
      {
        continue;
      }
      ++count;
      Require(g.tag.value == Tags[0] && g.tag.dx == 0 && g.tag.dy == 0);
      const double Px = x + .5, Py = y + .5;
      const double B1 = (Px - X0) / W, B2 = (Py - Y0) / H;
      Near(g.weight, o.weight);
      Near(g.light.value, o.light);
      Near(g.light.value,
           (1 - B1 - B2) * Lights[0] + B1 * Lights[1] + B2 * Lights[2]);
      Near(g.light.dx, (Lights[1] - Lights[0]) / W);
      Near(g.light.dy, (Lights[2] - Lights[0]) / H);
      double dx[2], dy[2];
      for (int c = 0; c < 2; ++c)
      {
        Near(g.uv.value[c], o.uv[c]);
        Near(g.uv.value[c], value(Px, Py, c));
        dx[c] =
            (value(Px + Step, Py, c) - value(Px - Step, Py, c)) / (2 * Step);
        dy[c] =
            (value(Px, Py + Step, c) - value(Px, Py - Step, c)) / (2 * Step);
        Near(g.uv.dx[c], dx[c]);
        Near(g.uv.dy[c], dy[c]);
      }
    }
  }
  Require(count != 0);
  std::printf("wide=%d clipSide=%d: %zu pixels, workspace %zu bytes\n", wide,
              clipSide, count, pipeline.RequiredBytes());
}
}  // namespace

int main()
{
  for (bool wide : {false, true})
  {
    for (int clipSide : {-1, 0, 1})
    {
      Check(wide, clipSide);
    }
  }
}
