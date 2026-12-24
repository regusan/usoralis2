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
