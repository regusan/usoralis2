#include <usoralis/Renderer.hpp>

#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace usoralis::detail
{
// この翻訳単位でしか使用しない動的リンク処理。
namespace
{
// 必要な属性の位置を検索し、名前・型・サイズ・アラインメントの互換性を確認する。
/// @brief 要求された属性を照合し、ストリームの添字を返す。
size_t Find(std::span<const Stream> streams, AttributeDesc wanted)
{
  size_t found = streams.size();
  for (size_t i = 0; i < streams.size(); ++i)
  {
    const auto& a = streams[i].desc;
    // HASHで候補を絞り、名前でも比較して衝突に対処する
    if (a.hash != wanted.hash || a.name != wanted.name)
    {
      continue;
    }
    if (found != streams.size() || a.type != wanted.type ||
        a.size != wanted.size || a.alignment != wanted.alignment)
    {
      throw std::runtime_error("invalid attribute: " +
                               std::string(wanted.name));
    }
    found = i;
  }
  if (found == streams.size())
  {
    throw std::runtime_error("missing attribute: " + std::string(wanted.name));
  }
  return found;
}

// 要求された属性順にストリーム記述子を並べ直す。元の頂点データは移動しない。
/// @brief 要求された属性順にストリームを並べ直す。
std::vector<Stream> Link(std::span<const Stream> streams,
                         std::span<const AttributeDesc> required)
{
  std::vector<Stream> result;
  for (auto attr : required)
  {
    result.push_back(streams[Find(streams, attr)]);
  }
  return result;
}

}  // namespace
}  // namespace usoralis::detail

namespace usoralis
{

// シェーダーの組み合わせに依存しない共通の描画処理。
void Draw(const Mesh& mesh, BoundVertexShader vs, BoundPixelShader ps,
          Framebuffer& target, DepthBuffer* depth)
{
  using detail::DescribeField;
  using detail::Find;
  using detail::Link;

  // 1. 入力検証: 三角形のインデックス数と参照範囲を確認する。
  if (mesh.indices.size() % 3)
  {
    throw std::runtime_error("invalid triangles");
  }
  for (auto i : mesh.indices)
  {
    if (i >= mesh.vertexCount)
    {
      throw std::runtime_error("invalid index");
    }
  }
  // 2. Mesh → VS: 必要な属性を検索し、VertexInの宣言順に並べる。
  const auto VertexInput = Link(mesh.attributes, vs.shader.input);
  for (const auto& stream : VertexInput)
  {
    if (stream.count < mesh.vertexCount || (mesh.vertexCount && !stream.data))
    {
      throw std::runtime_error("invalid stream length");
    }
  }

  // 3. VS → PS: VSの全出力を記述し、必要な出力スロットを検索する。
  std::vector<Stream> outputs;
  for (auto desc : vs.shader.output)
  {
    outputs.push_back({desc, nullptr, mesh.vertexCount});
  }
  // clipPositionはPSが要求しなくてもラスタライザに必須。
  const auto Position = Find(outputs, DescribeField<Vec4>("clipPosition"));
  std::vector<size_t> slots;
  for (auto desc : ps.shader.input)
  {
    slots.push_back(Find(outputs, desc));
  }

  // 4. 中間SoAの実体と、VSへ渡す書き込みポインタ配列を準備する。
  std::vector<std::vector<std::byte>> storage(outputs.size());
  std::vector<std::byte*> write(outputs.size(), nullptr);
  // サンプルではvectorでMesh全体分を確保する。実機向けの固定バッファ化は未実装。
  auto allocate = [&](size_t slot)
  {
    const auto Size = outputs[slot].desc.size;
    if (mesh.vertexCount > std::numeric_limits<size_t>::max() / Size)
    {
      throw std::runtime_error("varying buffer size overflow");
    }
    storage[slot].resize(mesh.vertexCount * Size);
    write[slot] = storage[slot].data();
    outputs[slot].data = write[slot];
  };
  allocate(Position);
  for (auto slot : slots)
  {
    if (slot != Position)
    {
      allocate(slot);
    }
  }
  // PS入力順に並べた読み出し用ストリームを作る。
  const auto PixelInput = Link(outputs, ps.shader.input);

  // 5. カーネル実行: 頂点処理完了後、同じ中間SoAをラスタカーネルから参照する。
  vs.shader.execute({VertexInput, write, mesh.vertexCount, vs.uniform});
  ps.shader.execute(
      {outputs[Position], PixelInput, mesh.indices, ps.uniform, target, depth});
}

}  // namespace usoralis
