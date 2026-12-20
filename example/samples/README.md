# 同じサンプルを別のターゲットで描く

共通の描画コードは `example/samples/<名前>/`、BMP・PPM保存や結果の判定はホストのランナー、LCD転送はPicoランナーに置く。解像度、作業領域の置き場所、最終出力はランナー側で選ぶ。描画方式に必要な内部表現（D16、可視ID、G-buffer、履歴など）まで表示色の形式に合わせる必要はない。

## 最小例：同じ三角形をBMPとLCDに出す

| 場所 | 責務 |
| --- | --- |
| `triangle/Triangle.hpp` | `samples::triangle` の VS、`Shade`、`Scene::Prepare` と `RenderFrame`。テクスチャ読み込み、メモリ確保、固定解像度、表示処理を持たない。 |
| `triangle/Triangle.cpp` | 頂点・インデックスと共通の材質。メッシュは静的データへの非所有ビュー。 |
| `../headless/Triangle.cpp` | 640×480 RGB888に直接描き、24ビットBMPを保存する。 |
| `../pico/Triangle.cpp` | 240×240 RGB565。アプリ側PSの最後で `Rgb565(Shade(...))` に詰め、既存LCDドライバーで同期転送する。RGB888中間面は不要。 |
| `../validation/Vertex.cpp` の `triangle` | 元の384×256の検証条件を保つヘッドレス版。 |

各アプリは色バッファと作業領域を所有し、クリアしてから非所有ビューを渡す。
この三角形はD16も画素履歴も不要。`RenderFrame` は必要な場合のみ
呼び出し側の深度ビューを受け取る。PSの戻り値型と描画先の画素型は一致させる。
リンク時と描画時には同じシェーダーを使う。異なるPSへ切り替えるときは改めて
`Prepare` する。メッシュや束縛したUniformは描画し終わるまで保持する。

## 他の描画例を探す

| ディレクトリ | 共通の処理 | ホストの入口 |
| --- | --- | --- |
| `mesh/`・`bunny/` | 基本メッシュとBunnyのシェーダー、メッシュ束縛、描画 | `../bmp/main.cpp`・`../bmp/Bunny.cpp` |
| `vertex/`・`probes/` | テクスチャの補間、頂点圧縮、ボーン描画、ワイヤーフレーム・D16の挙動 | `Vertex.cpp`・`Probes.cpp` |
| `layout/`・`courtyard/` | ストライド付きミニマップ、シャドウ、ポータル、それらを使う中庭 | `Layout.cpp`・`Courtyard.cpp` |
| `composition/`・`deferred/` | デカール・半透明合成、G-buffer・ID・選択表示 | `Composition.cpp`・`Deferred.cpp` |
| `hiz/`・`tile/`・`tile_deferred/` | 深度階層、タイル振り分け、可視IDの確定と着色 | `HiZ.cpp`・`Tile.cpp`・`TileDeferred.cpp` |
| `depth_cutout/` | カットアウトと深度プリパス（公開API版とアプリ実装版） | `DepthCutout.cpp` |
| `ibl/`・`screen_space/` | 環境照明、SSAO・SSR・TAA | `Ibl.cpp`・`ScreenSpace.cpp` |

表の単独ファイル名は `../validation/` 配下。シーン生成やアセットの準備は必要に応じて各ディレクトリの `.cpp` に置き、`.hpp` をインクルードするだけで画像を読んだり重いデータを初期化したりしない。`bench/Shaders.hpp` にはPicoベンチで使用する共通の負荷・シェーダーがある。高負荷デモの全種類をPicoファームウェアに組み込むわけではない。

各効果の出力ファイル名と技術上の制約は[検証サンプル一覧](../validation/README.md)を参照。

## ホストから試す

GCC 16以降（`-freflection` 対応）、CMake 3.30以降、Ninjaを用意する。

```sh
git submodule update --init --recursive
cmake -S . -B build/host -G Ninja -DCMAKE_CXX_COMPILER=g++-16 \
    -DCMAKE_CXX_SCAN_FOR_MODULES=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build/host --target usoralis-triangle-bmp
build/host/example/headless/usoralis-triangle-bmp triangle.bmp
```

SDLなどのウィンドウ表示はこの変更には含めない。Windowsネイティブでは
未検証で、MSVCは対象外。LinuxとGCC 16でヘッドレス実行を検証する。

## Pico 2

リポジトリのPico用ツールチェーンとSDKを使い、`USORALIS_PICO=ON` の
ビルドディレクトリで `cmake --build build/pico --target usoralis-pico-triangle`
を実行する。既存の `example/pico/Board.hpp` の配線とST7789を使い、
定格クロックで静止画を1回転送する。ファームウェアは自動書き込みしない。
