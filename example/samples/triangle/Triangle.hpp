#pragma once

#include <usoralis/Renderer.hpp>

namespace samples::triangle
{
/// @brief 頂点位置以外の入力を持たないステージに使う。
struct Empty
{
};

/// @brief クリップ座標で記述した三角形の頂点。
struct VertexIn
{
  usoralis::Vec4 position;
};

/// @brief 位置をそのままラスタライザーに渡す。
struct VertexOut
{
  usoralis::Vec4 clipPosition;
};

/// @brief 塗りつぶし色を指定する。
struct Tone
{
  usoralis::Color color;
};

/// @brief クリップ空間に置いた頂点を変換せずに渡す。
inline VertexOut Position(const VertexIn& in, const Empty&)
{
  return {in.position};
}

/// @brief 格納形式に依存しない、三角形の共通の色計算。
inline usoralis::Color Shade(const Empty&, const Tone& tone)
{
  return tone.color;
}

/// @brief サンプル用の頂点とインデックスを指す非所有ビューを返す。
usoralis::Mesh Geometry();

/// @brief 共通の材質を返す。PSへの束縛中も参照先は有効。
const Tone& Material();

/// @brief 背景色の値を返す。クリアを行うのは各アプリ。
usoralis::Color Background();

/// @brief 描画先に依存しない、準備済みパイプラインとメッシュの束縛。
class Scene
{
 public:
  /// @brief 呼び出し側が選んだメッシュとPSを一度だけリンクする。
  template <class Pixel>
  usoralis::DrawResult Prepare(const usoralis::Mesh& mesh,
                               usoralis::BoundPixelShader<Pixel> ps)
  {
    const auto Result = usoralis::PreparePipeline(pipeline_, Vertex(), ps);
    if (Result != usoralis::DrawResult::Success)
    {
      return Result;
    }
    return usoralis::BindMesh(binding_, pipeline_, mesh);
  }

  /// @brief 呼び出し側のバッファに描画する。クリアや表示は行わない。
  template <class Pixel>
  usoralis::DrawResult RenderFrame(
      usoralis::RenderContext& ctx, usoralis::BufferView<Pixel> color,
      usoralis::BoundPixelShader<Pixel> ps,
      const usoralis::DepthBufferView* depth = nullptr) const
  {
    return usoralis::Draw(ctx, pipeline_, binding_, Vertex(), ps, color, depth);
  }

 private:
  usoralis::BoundVertexShader Vertex() const
  {
    return usoralis::MakeVertexShader<Position>()(empty_);
  }
  Empty empty_;
  usoralis::Pipeline pipeline_;
  usoralis::MeshBinding binding_;
};
}  // namespace samples::triangle
