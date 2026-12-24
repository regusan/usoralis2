# AKASHIO 2050 / CPUラスタライズデモ

S-04海水濾過設備を増設したv6海上基地を、uSolaris2の公開描画APIでレンダリングする独立したHost用サンプルです。実際に画像を生成したデモのソースを収録しています。ライブラリ本体や既存のサンプルに変更はありません。

このPRにはアセット、元のBlenderファイル、レンダリング済み画像、実行バイナリは収録していません。別途配布済みの `AKASHIO_US2_geometry.zip` と `AKASHIO_US2_maps.zip` から `assets/` を用意してください。出典は [CREDITS.md](CREDITS.md) を参照してください。

## 実行（Linux x86-64）

リポジトリのルートから：

```bash
git submodule update --init --recursive
cd example/akashio
CXX=g++-16 ./build.sh
./akashio assets list
./akashio assets "KB 01" 1200 769 deck.ppm
./akashio assets "CAM 01" 1200 769 overview.ppm
python3 viewer.py --assets assets
```

GCC 16以降、C++26、`-freflection` が必要です。別のGLMの場所を使う場合は `GLM_ROOT` を指定可能です。静止画はデフォルト4×MSAA、操作ビューは1×です。環境変数 `AKASHIO_MSAA=1` または `AKASHIO_MSAA=4` で切り替えできます。

操作ビューアはPython 3/Tkinterとディスプレイが必要です。WASD：前後左右、QE：上下、矢印/ドラッグ：視線、Shift：加速。13視点を選択できます。独立したデモのため、既存Host/Picoビルドの対象には加えていません。Windowsネイティブ・Pico・ESP32-P4での動作は未検証です。

## ソース構成

| ファイル | 内容 |
|---|---|
| `main.cpp` | アセット読込、クラスタの視錐台カリング、タイル分割、描画パイプライン、可視面シェーディング、平面反射、PPM出力 |
| `fragment_raster.hpp` | 公開TriangleRasterizer・ForEachSpan・MakeInterpolatorによるカスタムラスタライズ |
| `visibility.hpp` | 方向光シャドウマップ、PCF |
| `shader.hpp` | GGX/Smith/Schlick、IBL、法線マッピング、水面、トーンマップ |
| `scene.hpp` | 別途配布するシーンのレイアウト |
| `material_patches.hpp` | このシーン専用の材質パラメータ補正 |
| `antialias.hpp` | 輪郭AA |
| `viewer.py` | 実レンダラーを呼ぶ操作ビューア |

頂点変換と可視判定はuSolaris2の `PreparePipeline` / `BindMesh` / `Draw` を利用します。利用側でFP32逆深度と重心・面IDを保存し、見える画素だけをシェーディングします。2光源の3段カスケードシャドウ、画像ベース照明、MSAA、平面反射を使用します。パストレーシング、レイトレーシング、物体への照明ベイク、Blenderレンダー画像の貼り付けはありません。

詳細は [SHADING.md](SHADING.md) を参照してください。実装はリアルタイム描画と同種の処理ですが、実速度はリアルタイムに未達です。

## 計測（配布版、クラウドLinux x86-64 / GCC 16.2）

約196万三角形・177材質の静的シーン。初期構築、画像保存、画面表示を除く1フレームの壁時計時間。

| 視点 | 解像度 | MSAA | 時間 |
|---|---:|---:|---:|
| S-04架台 | 1200×769 | 4× | 1.531秒 |
| 基地全景 | 1200×769 | 4× | 3.343秒 |
| バルブ | 960×616 | 4× | 0.900秒 |
| 海上から | 1100×705 | 4× | 1.706秒 |

操作向け640×410、1×、全景のウォームアップ後4フレーム中央値は0.982秒。詳細は [BENCHMARK.txt](BENCHMARK.txt)。元シーンの間接光、屈折、多重反射、体積霧は再現しきれていません。

## 確認

```bash
# ビューアのレンダラー通信確認（GUIなし）
python3 viewer.py --test --assets assets --width 640 --height 410
# 同一プロセス内で連続描画
./akashio assets "KB 01" 640 410 warmed.ppm 5
```

独立したテストソースも収録しています。assertを有効にしてビルドしてください。

```bash
g++-16 -std=c++26 -freflection -O2 -I../../include -I../../third_party/glm visibility_test.cpp ../../src/Renderer.cpp -o visibility-test
./visibility-test
g++-16 -std=c++26 -O2 shader_smoke.cpp -o shader-smoke
./shader-smoke assets/sky.pfm
```

元の .blend からのエクスポート用スクリプトと素材変換手順は別途配布済みの `AKASHIO_US2_demo.zip` に収録されています。アセット出典・権利条件は元の素材の条件を引き継ぎます。
