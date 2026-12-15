# 公開 API の描画サンプル

Linux ホスト向け。レンダラー本体を変えず、通常の C++ と公開 API を組み合わせる。モデル、テクスチャ、照明データはアプリで生成するため、追加アセットは不要。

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

## 頂点処理

| 実行ファイルと引数 | 出力 | 確かめること |
| --- | --- | --- |
| `app_vertex_demo triangle` | `triangle.bmp` | パススルー VS、単色 PS、三角形1枚の最小構成。 |
| `app_vertex_demo texture` | `texture_perspective.bmp`、`texture_linear.bmp` | 同じテクスチャと PS で、透視補正と画面線形の違いを見る。 |
| `app_vertex_demo packed` | `packed.bmp`、`float.bmp` | XY を `int16_t × 2` に圧縮して VS で復元。XY の容量は8→4バイトで、同じ格子上の float 版と画素が一致する。 |
| `app_vertex_demo arm` | `arm_00.bmp` ～ `arm_11.bmp` | 肩・肘・手首の親子変換を Uniform で渡す。頂点はそれぞれ1本のボーンに従う剛体スキニング。 |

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
| `app_deferred_demo` | `forward.bmp`、`deferred.bmp`、`normal.bmp`、`depth.bmp`、`ids.bmp`、`selection.bmp` | 法線とIDを構造体ターゲットへ、別パスではIDを整数ターゲットへ出力。Forwardとの色、ID、深度を画素単位で比較する。MRTではない。 |
| `hiz` | `hiz.bmp` | 先に描いた遮蔽物のD16から最大深度の階層を構築し、保守的に小メッシュを除外。除外なしと色・深度が一致する。 |
| `tile` | `tile.bmp` | アプリで候補を振り分け、32×32の作業バッファを再利用。全画面描画と色・深度が一致する。タイルフォワードであり、シェーディングは可視性確定後まで遅らせない。 |
| `tile_deferred` | `tile-deferred.bmp` | タイルの最終可視IDを先に確定し、見えた画素だけを着色。全画面・タイルフォワードと画素が一致する。定色の例で、属性の再構築や透過は行わない。 |
| `depth_cutout_fallback` | `depth-cutout-color.bmp`、`depth-cutout-visibility.bmp` | UV と被覆をレンダラーで描き、アプリが切り抜きと可視性を確定して着色。半透明のブレンドは行わない。 |
| `screen_space` | `screen-base.ppm`、`screen-ssao.ppm`、`screen-ssr.ppm`、`screen-taa.ppm` | 描画した G-buffer をアプリの CPU ループで処理する。SSR は画面外を参照せず、TAA は静止視点で複数のジッター付きサンプルを蓄積する。動きの再投影は行わない。 |

各サンプルの描画一致や処理回数は方式の検証用で、実行速度や Pico 実機上の性能を示す値ではない。
