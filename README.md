# uSoralis2

テンプレートメタプログラミングを活用し、C++で自由に記述できるシェーダーを中心としたソフトウェアレンダラを目指す。

HostのBMP出力およびPico 2向けのRGB565 LCD出力に対応する。Pico実機での性能・安定性は別途検証が必要。

Scanline2による走査線ラスタライズと属性増分補間を採用し、C++26の静的リフレクションでシェーダーを生成する。

三角形単位のStreaming IMRと64頂点のDirect Mapped VSキャッシュを採用し、メッシュ全体のVS出力を保持しない。D16深度バッファは複数Drawで共有できる。

## 描画API

`PreparePipeline`でMeshのIndex・属性を検証し、リンク結果と必要な作業領域を事前計算する。`Draw`ではUniformを変更できるが、同じシェーダーとIndex・属性レイアウトを使用する。

```cpp
static std::array<std::byte, 8192> workspace;
static usoralis::RenderContext context{workspace};
static usoralis::Pipeline pipeline;
static usoralis::DepthBuffer depth;

// 初期化時: meshとシェーダーの組み合わせをリンクする。
if (usoralis::PreparePipeline(pipeline, mesh, vs, ps) !=
    usoralis::DrawResult::Success)
{
    // エラー処理
    return;
}

// 毎フレーム: 複数Drawで深度を共有する。
depth.Clear();
const auto result = usoralis::Draw(context, pipeline, vs, ps, target, &depth);
```

Meshの頂点配列とIndexの寿命はPipelineを利用する間維持する。Indexや属性構成を変更したら再リンクが必要。作業領域不足はDrawResultで通知し、レンダラー内部でmallocを呼ばない。シェーダー自身とSDK内部の動的確保は別途検証が必要。

ビルド方法は[BUILD.md](BUILD.md)を参照。
