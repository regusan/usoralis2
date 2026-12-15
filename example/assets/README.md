# Stanford Bunny

出典: Stanford University Computer Graphics Laboratory, Stanford 3D Scanning Repository (`bun_zipper.ply`, 1994)。

https://graphics.stanford.edu/data/3Dscanrep/

取得元ミラー: https://github.com/google/draco/blob/main/testdata/bun_zipper.ply

元の頂点と面を保持し、面積重み付きの頂点法線を生成した。PLYのconfidence/intensityは未使用。商用利用にはStanfordの許可が必要。研究・無償再配布に使用する。

## LOD

同一の元メッシュから面の二次誤差（QEM）によるエッジ縮約で生成。境界に重みを付与し、リンク条件・面反転を検査した。LODごとに面積重み付き頂点法線を再計算し、未参照頂点を除去した（元のLOD0は従来どおり）。すべてのデータは `Bunny.hpp` に格納する。

| LOD | 頂点 | 三角形 |
| --- | ---: | ---: |
| 0 | 35947 | 69451 |
| 1 | 8273 | 16383 |
| 2 | 2100 | 4096 |
| 3 | 529 | 1024 |
| 4 | 134 | 256 |
| 5 | 54 | 100 |
