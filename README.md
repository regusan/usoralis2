# uSoralis2

テンプレートメタプログラミングを活用し、C++で自由に記述できるシェーダーを中心としたソフトウェアレンダラを目指す。

HostのBMP出力およびPico 2向けのRGB565 LCD出力に対応する。Pico実機での性能・安定性は別途検証が必要。

Scanline2による走査線ラスタライズと属性増分補間を採用し、C++26の静的リフレクションでシェーダーを生成する。

三角形単位のStreaming IMRと64頂点のDirect Mapped VSキャッシュを採用し、メッシュ全体のVS出力を保持しない。D16深度バッファは複数Drawで共有できる。

座標ベクトル `Vec2`・`Vec3`・`Vec4` はGLMの `glm::vec2`・`glm::vec3`・`glm::vec4` の別名。シェーダーとSoA属性にGLM型をそのまま使用できる。

描画例は[サンプルの共通部分と実行先](example/samples/README.md)、各効果の画像と再現方法は[描画検証の一覧](example/validation/README.md)を参照。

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
