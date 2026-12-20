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

## 2×2 VQテクスチャ

任意のシェーダーから `<usoralis/TextureVq.hpp>` を個別に使用できる。レンダラーや表示先に形式を追加する必要はない。直接色版と間接色版でID面は共通。各2×2ブロックに1バイトのパターンIDを持ち、行優先で並べる。必要なID数は `ceil(width/2) × ceil(height/2)`。端が奇数のときは外側のテクセルを読まない。

| ロード元 | 1パターンの内容（左上・右上・左下・右下） | RGB565・全256パターンの辞書サイズ |
| --- | --- | --- |
| 直接色 | RGB565 × 4 | 2,048 B。そのまま参照できる |
| 間接色 | パレットの色番号（8 bit）× 4 | 1,024 B ＋ パレット2〜512 B（1〜256色） |

色数とパターン数は独立。それぞれ1〜256で、番号255も使用可能。間接版はロード時に呼出側が用意した `VqBlock<Rgb565>` 配列に辞書だけを展開する（最大2,048 B）。画像全体の展開やヒープ確保はない。直接版・間接版とも描画時は「ブロックID → 辞書内のテクセル」の同じ経路で、パレットを引き直さない。

```cpp
using namespace usoralis;
// 直接色の辞書を使う場合は expanded の代わりにその辞書を直接 Create に渡す。
std::array<VqBlock<Rgb565>, 256> expanded;
if (!ExpandVqDictionary<Rgb565>(indexBlocks, palette, expanded))
{
  return;
}
auto texture = VqTextureView<Rgb565>::Create(
    width, height, ids, std::span(expanded).first(indexBlocks.size()));
if (texture)
{
  auto texel = texture->Fetch(x, y);  // x < width、y < height
}
```

`ids` と実行時の辞書はビューの使用中、内容を変更せず保持する。入力は型付き配列（RGB565 は `<usoralis/PixelFormats.hpp>`）であり、ファイルヘッダーやバイトオーダーは規定しない。UVの変換・wrap/clamp・フィルタとオフラインの辞書生成は呼出側の責務。

### ミップマップとLOD選択

`VqMipTextureView<Texel>` は、レベル0の寸法、レベルごとのブロックID面、全レベル共通の
展開済み辞書を参照する。各軸の次の寸法は `max(1, 寸法 / 2)`（整数の切り捨て）。
途中で終えてもよい。ID面のサイズは `ceil(width/2) × ceil(height/2)` バイトちょうどで、
行パディングはない。各段は同じ配列の部分ビューでも別の配列でもよい。

```cpp
const VqMipTextureView<Rgb565>::BlockIds levels[] = {
    baseIds, // 3 × 5 テクセル: 2 × 3 ID
    halfIds, // 1 × 2 テクセル: 1 ID
    lastIds, // 1 × 1 テクセル: 1 ID
};
if (const auto mip = VqMipTextureView<Rgb565>::Create(3, 5, levels, dictionary))
{
  const auto lod = mip->SelectLevel({duDx, dvDx}, {duDy, dvDy});
  if (const auto level = mip->Level(lod)) // 手動でレベル番号を渡してもよい。
  {
    // 範囲内のUVを level->width と height で整数座標に変換して参照。
    auto texel = level->texture.Fetch(0, 0);
  }
}
```

`SelectLevel` は画面で右と下に1画素進んだときの正規化UV差を受け取る。
元画像のテクセル単位に変換した2つの差の長さのうち、大きい方を `rho` とし、
`round(log2(rho))` を用意したレベル範囲に収める。中間では粗い方を選ぶ。
Mip番号を求めるための平方根や対数の呼び出しは不要。NaNを含む入力はレベル0、
無限大を含みNaNがない入力は最後のレベル。1段しかなければ常に0。

勾配の算出、ミップ画像や辞書の生成、異方性・段間のフィルタは行わない。三角形や走査行で
1回だけ選ぶか、画素ごとに選ぶかは呼出側が決める。`Level()` はIDの再検査や再展開をせず、
範囲外なら何も返さない。レベル表・各ID面・辞書は使用中に変更せず保持する。
