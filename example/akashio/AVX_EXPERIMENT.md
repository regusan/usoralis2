# AKASHIO: x86 CPU 命令セットの比較
既存デモから分けた実験ブランチ。ライブラリ本体とPicoの描画経路は変更しない。
MSAAなし、フルバッファ、海面パッチLOD、通常メッシュQEM LOD、高速PBRは
全モードで共通。モデル・テクスチャ・生成LOD・実行ファイルは含まない。

## ビルド・再現
GCC 16.2（C++26 reflection）を使用。GLMのセットアップは元のREADMEを参照。

```sh
# このディレクトリから
CXX=g++-16 GLM_ROOT=/path/to/glm ./build.sh
node build_lod.mjs /path/to/assets /tmp/opaque_lod.bin

AK_FULL_BUFFER=1 AK_LOD=1 AK_LOD_ERROR=.8 AK_LOD_NORMAL=.12 \
  AK_OPAQUE_LOD=/tmp/opaque_lod.bin AK_OPAQUE_TARGET=1000 \
  AK_OPAQUE_ERROR=.8 AK_OPAQUE_SPHERE=1 AK_TONE=fp16 \
  ./akashio /path/to/assets "CAM 01" 1200 769 /tmp/frame.ppm 3

node compare_simd.mjs ./akashio /path/to/assets /tmp/opaque_lod.bin /tmp/avx-test
```

方式 | 画面への投影 | ディスプレイ変換
--- | --- | ---
scalar (既定) | FP32・1頂点ずつ | 同じPBRのスカラー
avx2 | FP32×8 | FP32×8
avx512 | FP32×16 | FP32×16
fp16 | FP32×16 | FP16×32、sRGB LUTと量子化はFP32

命令セットは選択したカーネルにだけ有効化。未対応のCPUに明示選択した場合は
エラーで終了する（汎用ビルド全体に `-march=native` を付けない）。
`AK_PROJECT=scalar|avx2|avx512` で投影だけ別方式にできる。
頂点位置、深度、クリップ、PBR中の照明・影・水面反射はFP16化しない。
クリップ前に16三角形をまとめ、AoSの同じ頂点位置をgather。末尾、反射除外
が混在するブロックは元のスカラー。トーンマップは32画素ずつの一時SoA。
FP16で露出、輝度と脱彩度、ACES近似を実施。過大/負の放射輝度は
ブロック単位でFP32に戻し、画面右端の余りもFP32。FP16は近似であり数値一致
は保証しない。F16Cは半精度への変換だけで、FP16カーネルに利用しない。

## 照明後の実画像だけでカーネルを測る
上の単発レンダーに `AK_CAPTURE_HDR=/tmp/hdr.f32` を追加すると
トーンマップ直前の線形RGB float32を保存する。キャプチャ実行の時間は比較から除く。

```sh
g++-16 -std=c++23 -O3 -ffp-contract=off ToneCompare.cpp -o tone-bench
./tone-bench /tmp/hdr.f32
objdump -dC ./akashio | grep -E 'vgatherdps|v(add|mul|div)ph'
```
ToneCompareは同じ入力の整列済みSoAを9回測る。値は1スレッドのCPU時間で、
AoS→SoAの変換は含まない。実レンダー時間は変換・投影・可視性・シェーディング・
エッジAAを含み、ファイル入出力・起動時のシャドウ生成/LOD展開は除く。
比較スクリプトは1プロセス内の同じカメラで4方式を各1回ウォームアップ後、順序を
均衡化して8回ずつ測る。測定値を比較する際は全方式で同じ画素サイズ、
LOD値、ビルドフラグ、スレッド数、CPU条件を使う。

## 通常メッシュLOD
同じシーンの scene.bin と scene_manifest.json が必要。部品・材質ごとに
meshoptimizer 1.3.0で簡略化し、境界を固定。投影誤差は0.8 px、球近似、
面積1000 px/三角形が今回の比較値。生成される頂点コーナーの索引差分は
約21 MB (ディスク)で、研究用デモは起動時に約181 MB分の通常三角形へ展開する。
実行時ログの OPAQUE_SELECT と WATER_LOD を確認。
同梱の簡略化モジュールはMIT、package/LICENSE.mdを参照。

## 実測: Xeon Platinum 8573C、1200×769、CAM01 (2026-12-25 JST)
Linuxゲスト（9論理CPU）。AVX2、AVX512F/DQ/BW/VL、AVX512_FP16とF16Cの
各フラグを確認。各方式を選んで実行し、FP32投影にzmmのvgatherdps/vmulps、
FP16トーンにzmmのvmulph/vaddph/vdivphを逆アセンブルで確認した。

下表は各方式1フレームのウォームアップ後、同じバイナリ・同じカメラで8巡の中央値。
各行で順序を入れ替えた。2回目は全方式で負荷が高く、比較中に別のコンパイルも
重なったため、CPU専有結果ではない。合算CPUにはワーカーと画像出力が入り、
壁時計は画像出力を除く。このため異なる2種類の時間を直接割り算しないこと。

| 方式 | 全体A・壁時計 ms | 全体B・壁時計 ms | 全体B・合算CPU ms | トーン単体・1スレッドCPU ms |
|---|---:|---:|---:|---:|
| scalar | 1568 | 6192 | 12945 | 196.69 |
| avx2 | 1280 | 5779 | 13025 | 93.15 |
| avx512 | 1511 | 6294 | 13195 | 54.97 |
| fp16 | 1426 | 6025 | 12690 | 40.43 |

単体の対象は上記シーンから得た922,800画素。外れ値フォールバック0画素。
9巡・中央CPU時間でFP16は4.87倍、AVX512 FP32は3.58倍。これはトーンだけで、
投影、ラスタ、PBR照明、データのSoA化、スレッド待ちなどには適用できない。
全体Bでスカラーより速かった回数は8巡中AVX2が5、AVX512が3、FP16が4。
今回の投影は100BのAoS三角形からのgatherも必要で、現状はAVX512がフレーム最速
とも、FP16を使えば安定してフレームが速いとも断定できない。

海LOD 150,992三角形、設備LOD 881,609（反射パス837,574）。全方式同じ。
主パス world→clip 3,086,283 頂点、反射2,467,962 頂点、主シェーディング
922,800画素、水面603,432画素。捕捉した元のHDRからの誤差は、AVX2とAVX512
のFP32が全画素完全一致、FP16もAA前の全チャネルの最大差は1/255。
最終RGBにエッジAAを適用した後はFP16の平均差0.02727/255、約7.04%の
画素に何らかの差、差1を超えるのは702画素（0.076%）、最大差61/255。
エッジ判定の境界でごく一部の誤差が拡大するので、最大差を1と報告しない。

2回の実行で各方式の出力は同じ。PPMファイルSHA256：
- scalar / avx2 / avx512: `382e64248994df1648508277b55b5b58915f5c4a44bdc262bdba5d28150bf5b8`
- fp16: `9d2db9b26683792bebca17c5a5cec90559d658173a8dcad48058c02f590f4b1f`

### 計測後に追加した早期除外（既定OFF）
`AK_EMPTY_PIXEL_CULL=1` で全バッファの各三角形をピクセル中心の保守的なAABB
と比較し、必ず空のものをラスタ呼び出し前に除く。海・設備LODとは独立であり、
上表の全数値はOFF。streamプロトコルの `cull 0` / `cull 1` でも切替可能。
描画結果を照合する際は、同じSIMD方式のONとOFFを比較する。
統合済みのカウンター版で4方式×ON/OFFの8フレームを確認。各方式はON/OFFで
前記の最終画像SHAと完全一致した。主パスのカスタムラスタ呼び出しは
1,069,692→585,336、反射は904,457→250,018。主/反射のスパン数
972,700/121,290、深度判定数4,174,181/363,336、深度通過数2,078,234/59,461
はすべて一致した。360万三角形×ストライプケースのテストも通過。
これはラスタ呼び出しの削減であって、同じ割合のフレーム時間短縮を意味しない。

## Visibility buffer: pixel-parallel span experiment

`AK_VIS=scalar|avx2|avx512` independently selects visibility-raster span processing
(default `scalar`); `AK_VIS_MIN_SPAN=8` sets the minimum remaining span length
(1–8 or 1–16 per ISA). Geometry projection, LOD and early pixel-center AABB
culling are unchanged. Coverage is the existing exact fixed-point scanline
walker; it already returns covered intervals rather than testing all pixels
in a bounding rectangle. The SIMD kernels process *pixels inside that span*:

- Preserve the sequential FP64 reciprocal-depth addition and FP32 conversion
  exactly; reordering this recurrence could change depth ties.
- SIMD comparison against contiguous FP32 depth and masked depth write.
- Vectorized FP32 inverse-perspective denominator and two barycentric
  attribute planes, with exactly the same operation order as MakeInterpolator.
- AVX512 masked scatter of b, c and primitive ID into the existing
  12B/pixel AoS row-major VisPixel array. AVX2 has no scatter; it writes
  accepted AoS records individually after vector interpolation.
- Short spans and short tails use original scalar path. Partial vector
  loads/stores are masked and never touch the next row.

Actual compiled AVX512 kernel contains vcmpgt_oqps (zmm + k mask),
masked vdivps, masked vmovups, vscatterdps twice, and vpscatterdd;
AVX2 contains vmaskmovps, vmovmskps and vdivps ymm. The depth recurrence
still contains scalar vaddsd and vcvtsd2ss; this is deliberate, not a claim
of packed FP64 depth-plane evaluation. No PBR shading changes.

Run the standalone test with the same C++26 reflection compiler and GLM
as the demo:
```sh
g++-16 -std=c++26 -freflection -O3 -ffp-contract=off \
  -I../../include -I/path/to/glm VisibilitySpanTest.cpp -o vis-span-test
./vis-span-test
```
40,000 randomized spans passed bit-for-bit on AVX2 and AVX512, including
strict depth ties, NaNs, short masked tails and untouched pixels outside
the span.

Raw render verification (compile demo with -DAK_COUNTERS, set
AK_CAPTURE_VIS=/tmp/viscapture to dump main and reflected raw visibility and
depth buffers; captures are excluded from timing). Set AK_FULL_BUFFER=1,
AK_EMPTY_PIXEL_CULL=1, AK_LOD=1, AK_LOD_ERROR=.8, AK_LOD_NORMAL=.12,
AK_OPAQUE_LOD to matching generated file, AK_OPAQUE_TARGET=1000,
AK_OPAQUE_ERROR=.8, AK_OPAQUE_SPHERE=1; projection AVX512 and tone FP16
common to all policies. Stream `vis <mode> <minimum>` changes only
visibility span kernel for the next pose. Benchmark:
```sh
python benchmark_vis.py captured /path/to/assets /path/to/opaque_lod.bin ./akashio-counted
python benchmark_vis.py timing /path/to/assets /path/to/opaque_lod.bin ./akashio
```

All 15 actual frame cases (scalar, AVX2 minimum 8, AVX512 minimum 8/16/1;
240×240 CAM01, 1200×769 CAM01 and CAM10) matched the scalar policy exactly
in all 5 SHA256 comparisons (output PPM, main VisPixel/depth, reflected
VisPixel/depth). All coverage spans, depth tests/passes, final shade counts
were unchanged. Main-pass SIMD depth sample counts:

| Camera | Total tests | AVX2 min8 | AVX512 min8 | AVX512 min16 | AVX512 min1 |
|---|---:|---:|---:|---:|---:|
| 240×240 overview | 187582 | 45520 | 51555 | 27024 | 187582 |
| 1200×769 overview | 4174181 | 2208192 | 2401540 | 1601552 | 4174181 |
| 1200×769 waterline | 7538751 | 5214688 | 5542481 | 4313792 | 7538751 |

For AVX512 minimum 8 the average useful lanes per 16-lane block are
12.89, 13.65, 14.50 respectively. Minimum 1 uses vector instructions on
every depth sample but the 240px view averages only 2.01 active lanes,
and 1200px overview 3.91. The counts describe vector coverage, not speedup.

### Warm timing (non-instrumented release)

GCC 16.2, -O3 -ffp-contract=off, shared Xeon Platinum 8573C, 9 workers.
Same full-buffer + early cull + sea/opaque LOD, AVX512 projection, FP16 tone.
Each policy 5 frames in alternating order; first discarded, 4 warm frames.
Total render excludes output file write and startup. Draw is sum of main and
reflection US2 submission/raster time, not entire render. No raw capture or
AK_COUNTERS. Shared machine load varied substantially, so these are
observations, not statistically conclusive speedup claims.

| Size | Kernel/min | Frame median [range] ms | Draw median [range] ms | per-cycle median frame ratio | per-cycle median draw ratio |
|---|---|---:|---:|---:|---:|
| 240x240 | scalar/8 | 550.0 [502.6–764.2] | 247.0 [193.4–297.5] | 1.000 | 1.000 |
| 240x240 | avx2/8 | 410.7 [375.8–546.7] | 150.9 [129.4–236.9] | 0.734 | 0.660 |
| 240x240 | avx512/8 | 501.9 [395.2–678.6] | 215.7 [183.3–247.7] | 0.823 | 0.885 |
| 240x240 | avx512/16 | 526.2 [348.0–1359.7] | 249.3 [115.4–453.1] | 0.806 | 0.881 |
| 240x240 | avx512/1 | 582.0 [380.1–859.7] | 241.9 [161.7–450.5] | 0.910 | 0.967 |
| 1200x769 | scalar/8 | 1720.8 [1582.1–3552.4] | 544.2 [457.5–982.6] | 1.000 | 1.000 |
| 1200x769 | avx2/8 | 2092.1 [1622.2–3498.0] | 606.6 [558.0–836.4] | 1.110 | 1.231 |
| 1200x769 | avx512/8 | 1687.3 [1493.4–2048.8] | 457.7 [393.2–549.4] | 1.006 | 0.733 |
| 1200x769 | avx512/16 | 1823.3 [1352.6–2228.8] | 576.2 [382.2–756.6] | 1.090 | 1.087 |
| 1200x769 | avx512/1 | 1899.7 [1425.5–2126.3] | 594.1 [408.6–691.5] | 1.128 | 1.171 |

AVX2 min8 was the fastest observed 240px policy; AVX512 min8 reduced
1200px draw median (544.2→457.7ms) but did not establish whole-frame speedup
(per-cycle median frame ratio 1.006). Minimum 1 fills very few lanes per
block on short spans; forcing SIMD is not recommended. Keep scalar default,
and benchmark the alternative on a quiet or target machine.
