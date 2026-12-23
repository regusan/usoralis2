# ビルド

Host上のBMPサンプルとテスト、およびPico 2向けファームウェアを対象とする。HostではPico SDKは不要。

## 対象環境

- GCC 16以降 / libstdc++（C++26、`-freflection`）
- CMake 3.30以降 + Ninja（静的解析のみ3.25以降）
- Clang 22の`clang-format`を使用
- GLM 1.0.3をGit submoduleとして使用

```bash
git clone --recurse-submodules https://github.com/regusan/usoralis2.git
cd usoralis2
```

Ubuntu 24.04では既存の`bash scripts/setup-ubuntu.sh`でClangツールとGLMをセットアップできる。GCC 16以降は別途導入すること（既存スクリプトの標準GCCはC++26リフレクションに対応しない）。導入後は`CXX=g++-16 bash scripts/check-env.sh`で確認する。

## Debug / Release

```bash
CXX=g++-16 cmake --preset debug
cmake --build --preset debug
ctest --preset debug
CXX=g++-16 cmake --preset release
cmake --build --preset release
```

GCC 16が`g++`という名前で導入されている環境では`CXX=g++`を使用する。コンパイラ変更時は新しいビルドディレクトリを使用する。

## Dockerでの再現

```bash
docker run --rm -v "$PWD:/work" -w /work gcc:16.2.0-trixie bash -c 'apt-get update && apt-get install -y cmake ninja-build && cmake -S . -B build/docker -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build/docker && ctest --test-dir build/docker --output-on-failure'
```

## BMPサンプルとテスト

```bash
./build/debug/example/bmp/usoralis-bmp
./build/release/example/bmp/usoralis-bunny
./build/release/tests/usoralis-raster-bench --check
./build/release/tests/usoralis-raster-bench > results.csv
./build/release/tests/usoralis-attribute-check
```

`usoralis-bmp` は既存の3枚に加え、同じメッシュ・UV・Uniformを独自ラスタライザーに渡した `mesh_a_uv_raster.bmp` を出力する。対応する通常PS版は `mesh_a_uv.bmp`。ベンチマークは初期版・重心座標増分版・属性増分版を比較する。

Stanford Bunny（35,947頂点、69,451三角形）の位置・法線・インデックスをヘッダーから参照し、3方向のBMPを出力する。D16_UNORMのLESS深度テストで遮蔽を判定し、毎フレームの深度ソートは行わない。アセットの出典・利用条件は `example/assets/README.md` を参照。

## フォーマットと静的解析

```bash
cmake --build --preset debug --target format
cmake --build --preset debug --target format-check
```

静的解析時は `USORALIS_STATIC_ANALYSIS` を有効にし、Clang非対応のリフレクション構文だけを除外する。補間指定は `USORALIS_INTERPOLATION(Perspective)` などを使い、GCCでは従来のアノテーションに展開される。

```bash
cmake --preset tidy
cmake --build --preset tidy
```

静的解析用のメンバー列挙は空実装なので、展開されるラムダの特殊化までは検査できない。描画結果の検証には通常のGCCビルドを使用すること。VS Codeのclangdは `build/debug/compile_commands.json` を参照し、`.clangd` でリフレクション用オプションを除外する。

## 現在の制約

- Hostは320×240のRGB888、Picoは240×240のRGB565。D16は任意指定、近面クリッピングに対応する。完全な6面の同次クリッピング、カリングは未実装。
- 固定小数点の範囲外（±1024px）は旧方式へのフォールバックを使用する。
- 近似透視補正、64bit DDA、Uniformのスナップショットは実験のみで、採用していない。

## Pico 2 (RP2350, Arm Cortex-M33)

GCC 16以降のベアメタル用クロスコンパイラとCMake 3.30以降が必要。CIではCMake 3.31.6を使用する。標準の古いPico SDK付属コンパイラでは代用できない。

```bash
git clone --branch 2.2.0 --depth 1 --recurse-submodules https://github.com/raspberrypi/pico-sdk.git third_party/pico-sdk
export PICO_SDK_PATH="$PWD/third_party/pico-sdk"
# コンパイラのbinディレクトリをPATHに追加する。
# arm-pico2-eabiを使う場合は以下を設定する。
cmake --preset pico-release -DPICO_GCC_TRIPLE=arm-pico2-eabi
cmake --build --preset pico-release
```

成果物は usoralis-pico-demo.uf2（460 MHz）と usoralis-pico-demo-stock.uf2（定格）。基礎性能と描画デモを統合する。
旧uSolarisの筐体（ST7789 240×240、SPI1）に合わせる。配線は example/pico/Board.hpp で変更する。
GP10=SCK, GP11=MOSI, GP9=CS, GP8=DC, GP12=RESET, GP7=BL（アクティブHigh）。
旧版と同じ初期化値・SPIモード0・62.5 MHz要求値を使用する。実際のSPI周波数はUSBログに出力する。
460 MHz版は旧版の1.50 V・QMI 4分周（115 MHz）を使用する。定格外であり実機の安定性は保証しない。SELECTを押しながら起動すると定格に戻る。
参照: https://github.com/regusan/uSolaris/blob/7665fe7ada11d01d234f63b45ffb62335f5ae293/examples/pico/LcdDriver.hpp
LCDの電圧・バックライトの駆動回路を確認してから接続すること。
RGB565のフレームバッファ2面を静的に確保し、PIOへ16bit DMAで直接転送する。
BunnyはStreaming IMRと固定64頂点VSキャッシュを使い、LOD0〜5を選択できる。深度ソートは行わない。Pico実機での描画速度は未検証。
電源投入後にCPU・メモリ・LCD・描画の全ケースを自動実行する。QuickはCPU等50ms×3、描画30フレーム以上、回転36フレーム以上。50秒経過後は次の測定条件を省略する。Fullは従来の長時間測定を行う。USB未接続でも開始し、完了後は回転デモを表示しながらCSVを再送する。
Windowsでは `powershell -ExecutionPolicy Bypass -File tools/benchmark/Collect.ps1` でUSBシリアルの結果を集計できる。

### ベンチマークの条件

- `fp_*` の parameter は0が依存チェーン、1が独立4チェーン。FMAは2 FLOPとして数える。
- `flash_*` の parameter は作業セットのバイト数。ランダム読み出しは独立アドレスのアクセスレートであり、ポインタ追跡レイテンシではない。
- `triangle_count` は256組を超える三角形でインデックスを再利用する。CSVに実頂点数と事前計算したカバレッジ画素数も収録する。
- `interpolation` は0=なし、1=Flat、2=NoPerspective、3=Perspective 1成分、4=UV 2成分、5=4成分、6=8成分。
- `rasterizer_uv` は同じ16三角形のチェッカーを通常PS（0）と独自三角形処理（1）で比較する。LCD転送あり・なしを別々に記録する。
- `bunny_shader` と `bunny_rotation` は0=Unlit、1=頂点Lambert、2=ピクセルLambert、3=頂点Phong、4=ピクセルPhong、5=簡易GGX PBR、6=法線色（手続きMatCap風）。LOD3を使用する。
- `bunny_fixed` はFullでLOD0〜5、QuickでLOD3を計測する。
- 描画のみの行（triangles/s）にはクリア・頂点処理・ラスタライズ等を含む。frames/sはLCD転送込み。Bunnyのシェーディング画素数は未計測。`BENCH_CACHE`は描画のみの計測直後の1 Drawのキャッシュヒット・ミス数。
- 実機の実行時間はケース数と描画負荷による。結果はUSBで再送されるため、接続時刻が遅れても集計可能。

- XIPカウンタは各測定区間の前にリセットする。命令フェッチを含む区間全体の値であり、アセット単独のヒット率ではない。
- 回転条件は10度刻みの36視点を1セットとして計測する。
- GLMの行列演算には最適化による消去を防ぐためのメモリバリアが含まれる。MIPSはNOP列の実効値でCPU全般の命令実行性能ではない。

- 受信する行数を検証し、途中切断時は再送された完全な結果を待つ。描画のみ・LCD込みのFPSを個別に集計する。

### 操作

左側十字キーで視点回転、右側でズーム・横移動。STARTでマテリアル、SELECTでLODを変更する。
USBシリアルの RESET、BENCH QUICK、BENCH FULL、BENCH CPU、BENCH LCD、BENCH GPU、STOP、RESULT、MATERIAL 0〜6、LOD 0〜5、VIEW yaw pitch、ZOOM distance、ROTATE に対応する。
描画結果はQuickでは1区間（30フレーム以上）、Fullは3区間。LCDの60 FPSは実機測定で確認する。
