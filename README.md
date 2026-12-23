# uSoralis2

テンプレートメタプログラミングを活用し、C++で自由に記述できるシェーダーを中心としたソフトウェアレンダラを目指す。

HostのBMP出力およびPico 2向けのRGB565 LCD出力に対応する。Pico実機での性能・安定性は別途検証が必要。

Scanline2による走査線ラスタライズと属性増分補間を採用し、C++26の静的リフレクションでシェーダーを生成する。

三角形単位のStreaming IMRと64頂点のDirect Mapped VSキャッシュを採用し、メッシュ全体のVS出力を保持しない。D16深度バッファは複数Drawで共有できる。

座標ベクトル `Vec2`・`Vec3`・`Vec4` はGLMの `glm::vec2`・`glm::vec3`・`glm::vec4` の別名。シェーダーとSoA属性にGLM型をそのまま使用できる。

## 描画API

`PreparePipeline`でシェーダー間の属性と作業領域を決め、`BindMesh`でMeshのIndexと頂点入力を検証する。同じPipelineを複数のMeshで使える。色・深度・作業領域はアプリが用意し、レンダラーはクリアしない。

```cpp
using namespace usoralis;

constexpr int width = 320, height = 240;
static std::array<Color, width * height> color;
static std::array<uint16_t, width * height> depth;
static RenderStorage<8192, 16> scratch;
static Pipeline pipeline;
static MeshBinding binding;

if (PreparePipeline(pipeline, vs, ps) != DrawResult::Success ||
    BindMesh(binding, pipeline, mesh) != DrawResult::Success)
{
    return;
}

auto context = scratch.Context();
color.fill({});
depth.fill(0xffffu);
const BufferView colorView{color, width, height, width};
const DepthBufferView depthView{depth, width, height, width};
const auto result = Draw(context, pipeline, binding, vs, ps, colorView, &depthView);
```

カラーターゲットの要素型はPSの戻り値型と同一。depthはD16でカラーと同じ幅・高さとし、行strideは個別に指定できる。strideは要素数。ビューとその行間の余白はアプリ所有で、描画はビューの範囲だけを書き込む。

省略時はビュー全体へ描画する。最後の引数に `Viewport{x, y, width, height}` を渡すと、ビュー内の指定位置へ投影する。ビューと重ならない領域には書かない。

頂点・Indexの実体はMeshBindingを利用する間保持する。構成を変更したら再バインドする。UniformはDrawごとに差し替え可能。同じ作業領域は逐次Drawで共有でき、並列Drawには別々の領域が必要。作業領域不足は`DrawResult::InsufficientWorkspace`を返す。

ビルド方法は[BUILD.md](BUILD.md)を参照。

## ピクセル入力で画面空間の勾配を読む

頂点シェーダーは普通の `Vec2 uv` を出力する。ピクセルシェーダーが同名の
`Gradient<Vec2> uv` を宣言した場合だけ、値と画面で右・下へ1画素進む方向の偏微分を受け取れる。

```cpp
struct PixelIn { usoralis::Gradient<usoralis::Vec2> uv; };
Color Shade(const PixelIn& in, const Material& material)
{
  const auto& [value, dx, dy] = in.uv;
  return material.Sample(value, dx, dy); // サンプリングとMip選択はユーザーのPS側
}
```

`Perspective`（既定）は画素中心での `(属性/w)/(1/w)` の微分。`NoPerspective`
は画面上の一定の勾配、`Flat` は第1頂点の値と勾配 `T{}`（独自型ならゼロを表すこと）。
隣接画素のシェーダーを呼ばないので三角形の境界でも勾配が定義される。
複数属性で個別に指定でき、勾配を要求しない属性の計算や頂点キャッシュ容量は増えない。

## 三角形の走査を差し替える

通常のPSなら `MakePixelShader<Shade>()(uniform)` のまま。三角形の被覆・シェーディング・格納を自分で行う場合だけ、同じ位置に `MakeTriangleRasterizer<Raster>()(uniform)` を渡す。いずれも `PreparePipeline → BindMesh → Draw` は共通で、メッシュの型・SIMD幅・走査方向は契約に含まない。

```cpp
struct In {};
struct Ink { std::uint16_t color; };

// 深度バッファを使わずにRGB565の色ターゲットを塗る。
void Raster(const usoralis::ScreenTriangle<In>& tri,
            const usoralis::RasterContext<std::uint16_t, Ink>& ctx)
{
  tri.ForEachSpan(ctx.bounds, [&](int y, int left, int right) {
    auto* row = ctx.target.pixels.data() + size_t(y) * ctx.target.stride;
    std::fill(row + left, row + right, ctx.uniform.color);
  });
}

const Ink ink{0xf800};
const auto stage = usoralis::MakeTriangleRasterizer<Raster>()(ink);
// 従来のpsの位置にstage: PreparePipeline(pipe, vs, stage);
// BindMesh(binding, pipe, mesh); Draw(context, pipe, binding, vs, stage, target);
```

各呼び出しは近遠面クリップ後の三角形1枚分。三角形がクリップされると、元の三角形1枚から0回または複数回呼ばれる。頂点順を維持し、背面除去は行わない。`screen[i]` はターゲット全体基準の画素座標、`invW[i]` は1/w、`ndcZ[i]` はz/w、`values[i]` はリンクした属性の値。XYは頂点自体をクリップせず、`ctx.bounds` がビューポートとターゲットの交差（半開区間）を示す。独自処理はこの範囲を守り、必要ならD16のテスト・更新を行う。深度が無効（未指定、またはAlways＋書込なし）なら `ctx.depth == nullptr`。D16のstrideは色と独立。`tri` と `ctx` はコールバック内のみ有効。

`ForEachSpan` は任意。使わなければ走査線は生成されない。自前のタイル走査でも、必要なら `auto sample = tri.MakeInterpolator();` を一度作り、`sample(x,y)` で画素中心の `In`（要求した `Gradient<T>` を含む）を得られる。いずれの補助も使用しなければ、その処理は発生しない。

動く利用例：[単色PSと独自走査の最小例](example/validation/Vertex.cpp)、[Hostの切り替え](example/bmp/main.cpp)、[RGB888/RGB565で共用するUV走査](example/common/Scene.hpp)。[ビルド・実行手順](BUILD.md)も参照。
