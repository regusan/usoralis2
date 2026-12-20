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
| `vertex/`・`probes/` | 直接色VQテクスチャの補間とLOD、頂点圧縮、ボーン描画、ワイヤーフレーム・D16の挙動 | `Vertex.cpp`・`Probes.cpp` |
| `octopus/` | 8本の腕が滑らかに曲がるタコ。1頂点につき隣接2骨の重みで位置と法線を変形 | `Octopus.cpp` |
| `layout/`・`courtyard/` | ストライド付きミニマップ、シャドウ、ポータル、それらを使う海上搬送基地 | `Layout.cpp`・`Courtyard.cpp` |
| `composition/`・`deferred/` | デカール・半透明合成、G-buffer・ID・選択表示 | `Composition.cpp`・`Deferred.cpp` |
| `hiz/`・`tile/`・`tile_deferred/` | 深度階層、タイル振り分け、可視IDの確定と着色 | `HiZ.cpp`・`Tile.cpp`・`TileDeferred.cpp` |
| `depth_cutout/` | カットアウトと深度プリパス（公開API版とアプリ実装版） | `DepthCutout.cpp` |
| `ibl/`・`screen_space/` | 環境照明、SSAO・SSR・TAA | `Ibl.cpp`・`ScreenSpace.cpp` |

表の単独ファイル名は `../validation/` 配下。シーン生成やアセットの準備は必要に応じて各ディレクトリの `.cpp` に置き、`.hpp` をインクルードするだけで画像を読んだり重いデータを初期化したりしない。`bench/Shaders.hpp` にはPicoベンチで使用する共通の負荷・シェーダーがある。高負荷デモの全種類をPicoファームウェアに組み込むわけではない。

各効果の出力ファイル名と技術上の制約は[検証サンプル一覧](../validation/README.md)を参照。

着陸標識のVQ例は64²と32²の2段を238個のRGB565パターンで共有する。
データはID面1,280 B＋辞書1,904 B＝3,184 B（同じ寸法のRGB565二段は10,240 B）。
コンパイル時に元絵から重複パターンをまとめ、描画時に元絵や展開バッファは持たない。
ミップを選ぶのは描画前の一度だけで、PSは選択済みレベルを読む。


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

[Pico用ツールチェーンとSDKの準備](../../BUILD.md#pico-2-rp2350-arm-cortex-m33)後、
`USORALIS_PICO=ON` のビルドディレクトリでサンプルを選んでビルドする。

```sh
cmake --build build/pico --target usoralis-pico-deferred
```

生成された `build/pico/example/pico/usoralis-pico-deferred.uf2` をPico 2へ書き込む。
各サンプルは独立したUF2。既存の `example/pico/Board.hpp` の配線とST7789を使う。
これらのサンプルではオーバークロックもPSRAMも使わない。複数の描画関数が重なる例には、
Pico 2の単コア実行に限り、隣接するscratchバンクを合わせた8 KiBのスタックを確保する。一部の比較・アニメーションは
自動で切り替え、静止画は転送後そのまま表示する。

| ターゲット（先頭は共通の `usoralis-pico-`） | Pico側の簡略化と用途 |
| --- | --- |
| `triangle`・`mesh` | 単一のRGB565で三角形、UVとライティングの切り替え |
| `bunny` | LOD3（1,024三角形）を3方向から描画 |
| `texture`・`packed`・`arm` | VQ矢印テクスチャを透視補正、線形補間、縮小時のLOD比較で表示、圧縮頂点とfloatの交互表示、3ボーンのロボットアーム |
| `octopus` | 33骨で泳ぐタコを240×240のRGB565＋D16に直接描画。ホストと同じアニメーション |
| `wire`・`d16`・`minimap` | 画素距離の線、深度の量子化、stride付きの部分ビュー |
| `shadow`・`portal` | 64×64シャドウマップ、別の画面をD16で合成 |
| `depth-cutout`・`hiz` | `discard`／`DepthState` で同じ色面を2パスに再利用、8×8画素単位のHi-Z |
| `tile`・`tile-deferred` | 16×16のタイルを再利用し、RGB565は16行分ずつ作って送信 |
| `deferred` | 4バイトのG-bufferとD16。照明後はRGB565を1行ずつ出力 |
| `decal`・`transparency` | D16からデカールを投影、半透明は16行ずつ処理 |
| `ibl`・`courtyard` | [スタジオ照明](ibl/README.md)の拡散はAmbient Cube、鏡面だけキューブを参照。海上搬送基地は96×96シャドウと真上の60×60ミニマップを使う静止画（SSRはホストのみ） |
| `screen-space` | 128×128でSSAO・SSR・移動カメラTAAを検証し、240×240へ拡大して順番に表示 |

通常の240×240ターゲットはRGB565・D16それぞれ112.5 KiBで、必要な面だけサンプル側が確保する。
`deferred` の各画素はOctahedral法線16ビットとID16ビット。D16とは別に保持し、
4バイトのG-bufferとD16の合計は337.5 KiB。照明結果の転送は480バイトの2行バッファを
交互に使うため、全面のRGB888／RGB565中間面は持たない。
`tile-deferred` は法線面を作らず、タイル内の可視IDとD16から色を決める。

`screen-space` は位置をD16から復元し、法線はOctahedral 8ビット×2、反射の有無は別メンバー。
128×128の色・深度履歴を含む作業面は224 KiB（14 B/画素）。PicoではLCDの解像度やホスト版の画質・
再投影手順をそのまま複製せず、各効果が動くことを確認するための縮小版。

ターゲットとしてビルドできることと、実機で性能が出ることは別。ホストの検証画像や
クロスビルド結果からPico実機のFPS、LCD転送の正否、消費電力は判断しない。
