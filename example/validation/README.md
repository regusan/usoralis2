# 公開 API の描画サンプル

Linux ホスト向け。レンダラー本体を変えず、通常の C++ と公開 API を組み合わせる。モデル、テクスチャ、照明データはサンプルに含むため、ビルドに追加アセットは不要。

## ビルドと実行

GCC 16 以降、CMake 3.30 以降、Ninja が必要。リポジトリのルートから実行する。

```sh
git submodule update --init --recursive
cmake -S example/validation -B build/validation -G Ninja \
    -DCMAKE_CXX_COMPILER=g++-16 -DCMAKE_BUILD_TYPE=Release
cmake --build build/validation --parallel
ctest --test-dir build/validation --output-on-failure
```

CTest では画像を `build/validation/output/<テスト名>/` に出力する。個別実行する場合は `build/validation/app_vertex_demo triangle` のように指定する。直接実行時の出力先はカレントディレクトリ。

描画実装は [`../samples/` の共通サンプル](../samples/README.md) にあり、このディレクトリのランナーはアセットやバッファの準備、画像保存、結果のチェックを担当する。例: `Vertex.cpp triangle` の384×256版とPicoの240×240版は同じ `samples::triangle::Scene` を使う。全20テストを実行するには設定時に `-DUSORALIS_VALIDATION_NATIVE_DEPTH=ON` を付ける。

## 統合デモ：海上搬送基地

手前のロボット作業デッキを連絡橋2本で中央の荷役デッキにつなぐ。奥には太陽電池架台のデッキと管制所、海面には船と防波堤を置く。設備はすべてサンプル内の形状で、GLBや外部素材の読み込みはない。空間に投影する小さな材質テクスチャは[生成画像などから焼き込む](../samples/courtyard/GeneratedMaterials.md)。

- **LOD**: 各区画の見かけの大きさを計算し、遠くでは手すり・配管とパネルの区切りなどを省く。甲板、橋、機器の大形の輪郭は両LODで残す。 `--lod=full` と `--lod=low` で固定できる。使用領域は既存の固定長SoA。
- **ミニマップ**: 本描画に使ったメッシュを、真上の正射影カメラで描く。3Dシーンと別の手描き地図は作らず、メインパスで使い終えた影用D16の先頭だけを深度として再利用する。
- **材質**: 甲板の骨材とパネル目地、鉄骨の雨筋・潮汚れ、太陽電池セル、窓、コンテナの波板、海面の波と色むらを表す。甲板のコンクリート、鋼材、太陽電池とコンテナには画像生成した4素材を使う。ホストでは一部にフィルタと弱い鏡面光を使う。Pico 2では近傍参照と簡易の材質照明を使い、テクスチャ用の常駐RAMバッファは追加しない。 `--flat --no-ssr` は材質比較用で、同じ視点で `offshore_flat_*.bmp` を出力する。
- **SSR（ホスト版）**: 海面の画素をD16から復元し、反射レイを投影しながら画面内の深度と交差させる。見つかった不透明物だけを元のRGB565画像からサンプルする。画面端で薄くし、画面外や交差なしでは海の元色を保つ。全画面RGB565のコピーを読み取り専用にして反射同士が混ざらないようにする。Pico 2ではこのコピーもSSRも使わない。

`courtyard` は720×448の画像を3時点で描き、`offshore_*.bmp`（SSRあり）と `offshore_no_ssr_*.bmp`（同じフレームの反射なし）を出力する。`courtyard --pico` は240×240、96×96のシャドウマップ、60×60のミニマップで `offshore_pico_*.bmp` を生成する。Pico 2のLCDサンプルは時刻0.42の静止画。実機FPSはこのホストテストでは測定しない。

## 頂点処理

| 実行ファイルと引数 | 出力 | 確かめること |
| --- | --- | --- |
| `app_vertex_demo triangle` | `triangle.bmp` | パススルー VS、単色 PS、三角形1枚の最小構成。 |
| `app_vertex_demo texture` | `texture_source.bmp`、`texture_perspective.bmp`、`texture_linear.bmp`、`texture_vq_minified.bmp` | 直接色2×2 VQの64×64着陸標識を透視／線形で比較。縮小画像は同じ28×28の見本で左がLOD 0固定、右がUV差から選ぶLOD 1。 |
| `app_vertex_demo packed` | `packed.bmp`、`float.bmp` | XY を `int16_t × 2` に圧縮して VS で復元。XY の容量は8→4バイトで、同じ格子上の float 版と画素が一致する。 |
| `octopus [--animate] [--pico] [--pigment]` | `octopus.bmp`・`octopus_rigid.bmp`・連番BMP（Pico相当の代表のみ接尾辞 `_pico`） | 8本の腕の2ボーンスキニングと剛体変形を比較。標準は4姿勢、`--animate` は3.2秒ループ用48姿勢。`--pigment` で姿勢を変えず色素胞風の模様だけを比較。 |
| `app_vertex_demo arm` | `arm_00.bmp` ～ `arm_11.bmp` | 固定台、肩、肘、二股グリッパーのある組立用ロボットアーム。頂点は1本のボーンだけに追従し、材質は関節の姿勢と独立。 |

`app_probes_demo wire` は対辺までの画素距離を線形補間して `wireframe.bmp` を描く。三角形の内部にも深度を書き、後ろの辺を隠す。ネイティブの線描画モードではない。`app_probes_demo d16` は `d16_precision.bmp` に、D16で同値になる0.25段差と区別できる2段差を比較する。同値の場合のみ先に描いた方が残ることを深度読み戻しで確認する。

## ビューと複数パス

| 実行ファイルと引数 | 出力 | 確かめること |
| --- | --- | --- |
| `layout_demos minimap` | `minimap.bmp` | 右上の47×40部分ビューに、親バッファの行間隔160を維持したまま描く。周囲に書き漏らさない。 |
| `layout_demos shadow` | `shadow.bmp` | 別視点のD16を次の PS で参照。光源パスでは汎用のカラー付き Draw を使い、ダミーRGB565を渡す。 |
| `layout_demos portal` | `portal_arch.bmp` | 別ターゲットをアーチ形の範囲内に合成。手前の物体は D16 で保持する。ステンシルや視点連動は使わない。 |
| `app_ibl_demo` | `ibl.bmp`、`ibl_cube_faces.bmp` | アプリで作った6面の環境マップを PS がサンプリングし、材質と粗さを比較。鏡面の事前計算は円錐平均を用いた教材向け近似。 |

`app_composition_demo` は `decal_before.bmp` と `decal.bmp` を生成する。D16 から見えている面の座標を復元し、アプリ側でデカールを投影する。同じプログラムの `transparency_unsorted.bmp` と `transparency_sorted.bmp` は、透明物体の入力順と奥→手前順を比較する。各層は不透明面の深度で隠面を除外し、アプリがアルファ合成する。一般の交差物体を解決する順序独立透過ではない。

## 可視性・遅延処理

| 実行ファイル | 出力 | 確かめること |
| --- | --- | --- |
| `app_deferred_demo` | `forward.bmp`、`deferred.bmp`、`normal.bmp`、`depth.bmp`、`ids.bmp`、`selection.bmp` | Octahedral法線16ビットとID16ビットを4バイトの構造体ターゲットに出力し、D16は別の面に保存。別パスの32ビットIDと深度は厳密一致、量子化なしのForwardとの色は許容差内で照合する。MRTではない。 |
| `hiz` | `hiz.bmp` | 先に描いた遮蔽物のD16から最大深度の階層を構築し、保守的に小メッシュを除外。除外なしと色・深度が一致する。 |
| `tile` | `tile.bmp` | アプリで候補を振り分け、32×32の作業バッファを再利用。全画面描画と色・深度が一致する。タイルフォワードであり、シェーディングは可視性確定後まで遅らせない。 |
| `tile_deferred` | `tile-deferred.bmp` | タイルの最終可視IDを先に確定し、見えた画素だけを着色。全画面・タイルフォワードと画素が一致する。定色の例で、属性の再構築や透過は行わない。 |
| `depth_cutout_fallback` | `depth-cutout-color.bmp`、`depth-cutout-visibility.bmp` | UV と被覆をレンダラーで描き、アプリが切り抜きと可視性を確定して着色。半透明のブレンドは行わない。 |
| `screen_space_compact` | `compact-base.ppm`、`compact-ssao.ppm`、`compact-ssr.ppm`、`compact-taa-raw.ppm`、`compact-taa-resolved.ppm` | Pico版と共通の128×128サンプル。SSAO・SSR・TAAそれぞれで最終表示色が変化し、TAAが履歴を採用・棄却することを確認する。 |
| `screen_space` | `screen-base.ppm`、`screen-ssao.ppm`、`screen-ssr.ppm`、`screen-taa.ppm`、`screen-taa-moving-base.ppm`、`screen-taa-moving.ppm` | G-buffer をアプリの CPU ループで処理する。SSR は画面外を参照せず、TAA は静止視点の蓄積と移動カメラの履歴再投影を比較。動く物体の追跡は対象外。 |

PS の `std::optional<Pixel>` と `DepthState` を備えたレンダラーでは、設定時に `-DUSORALIS_VALIDATION_NATIVE_DEPTH=ON` を渡すと `depth_cutout_native` も検証できる。先行パスの LESS・深度書き込みありと、色パスの EQUAL・深度書き込みなしを切り替える。非ネイティブ版との色・可視性の一致と、色パス後の深度不変を検証する。色書き込みを無効にはせず、先行パスのカラーにはカードの ID を出力する。

各サンプルの描画一致や処理回数は方式の検証用で、実行速度や Pico 実機上の性能を示す値ではない。
