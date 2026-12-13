#include <usoralis/Renderer.hpp>

#include <cstring>

namespace usoralis
{
namespace
{
constexpr size_t CacheSize = 64;
constexpr size_t TriangleSize = 3;
constexpr size_t MaxAttributes = 16;

/// @brief 属性の名前と型が一致するか検証する。
bool Matches(const detail::AttributeDesc& a, const detail::AttributeDesc& b)
{
  return a.hash == b.hash && a.name == b.name && a.type == b.type &&
         a.size == b.size && a.alignment == b.alignment;
}

/// @brief 要求された属性の位置を検索する。重複・不一致は失敗。
template <class T, class Get>
size_t Find(std::span<const T> source, const detail::AttributeDesc& wanted,
            Get get)
{
  size_t found = source.size();
  for (size_t i = 0; i < source.size(); ++i)
  {
    const auto& a = get(source[i]);
    if (a.name != wanted.name)
    {
      continue;
    }
    if (found != source.size() || !Matches(a, wanted))
    {
      return source.size();
    }
    found = i;
  }
  return found;
}
}  // namespace

DrawResult Draw(RenderContext& context, const Mesh& mesh, BoundVertexShader vs,
                BoundPixelShader ps, Framebuffer& target, DepthBuffer* depth)
{
  context.cacheStats = {};
  if (mesh.indices.size() % TriangleSize)
  {
    return DrawResult::InvalidMesh;
  }
  for (auto i : mesh.indices)
  {
    if (i >= mesh.vertexCount)
    {
      return DrawResult::InvalidMesh;
    }
  }
  if (vs.shader.input.size() > MaxAttributes ||
      vs.shader.output.size() > MaxAttributes ||
      ps.shader.input.size() > MaxAttributes)
  {
    return DrawResult::InvalidAttribute;
  }

  std::array<Stream, MaxAttributes> input{}, varying{};
  std::array<std::byte*, MaxAttributes> write{};
  std::array<size_t, MaxAttributes> slots{};
  auto streamDesc = [](const Stream& s) -> const detail::AttributeDesc&
  {
    return s.desc;
  };
  auto desc = [](const detail::AttributeDesc& a) -> const detail::AttributeDesc&
  {
    return a;
  };
  for (size_t i = 0; i < vs.shader.input.size(); ++i)
  {
    const auto Slot = Find(mesh.attributes, vs.shader.input[i], streamDesc);
    if (Slot == mesh.attributes.size())
    {
      return DrawResult::InvalidAttribute;
    }
    input[i] = mesh.attributes[Slot];
    if (input[i].count < mesh.vertexCount ||
        (mesh.vertexCount && !input[i].data))
    {
      return DrawResult::InvalidMesh;
    }
  }

  const auto Position =
      Find(vs.shader.output, detail::DescribeField<Vec4>("clipPosition"), desc);
  if (Position == vs.shader.output.size())
  {
    return DrawResult::InvalidAttribute;
  }
  for (size_t i = 0; i < ps.shader.input.size(); ++i)
  {
    slots[i] = Find(vs.shader.output, ps.shader.input[i], desc);
    if (slots[i] == vs.shader.output.size())
    {
      return DrawResult::InvalidAttribute;
    }
  }

  // バイト列としてコピーするため型付きアクセスやパディングは不要。
  size_t used = 0;
  auto allocate = [&](size_t slot)
  {
    if (write[slot])
    {
      return true;
    }
    const auto Size = vs.shader.output[slot].size;
    if (Size > (context.workspace.size() - used) / (CacheSize + TriangleSize))
    {
      return false;
    }
    write[slot] = context.workspace.data() + used;
    used += Size * (CacheSize + TriangleSize);
    return true;
  };
  if (!allocate(Position))
  {
    return DrawResult::InsufficientWorkspace;
  }
  for (size_t i = 0; i < ps.shader.input.size(); ++i)
  {
    const auto Slot = slots[i];
    if (!allocate(Slot))
    {
      return DrawResult::InsufficientWorkspace;
    }
    const auto Attr = vs.shader.output[Slot];
    varying[i] = {Attr, write[Slot] + Attr.size * CacheSize, TriangleSize};
  }
  if (used > context.peakBytes)
  {
    context.peakBytes = used;
  }
  const auto PositionAttr = vs.shader.output[Position];
  const Stream Clip{PositionAttr,
                    write[Position] + PositionAttr.size * CacheSize,
                    TriangleSize};

  // 32bitタグによりuint16の全範囲を使用可能。Drawごとに無効化する。
  std::array<uint32_t, CacheSize> tags;
  tags.fill(0xffffffffu);
  constexpr uint16_t LocalIndices[] = {0, 1, 2};
  detail::VertexJob vertexJob{std::span(input).first(vs.shader.input.size()),
                              std::span(write).first(vs.shader.output.size()),
                              1, vs.uniform};
  const detail::RasterJob Raster{
      Clip,         std::span(varying).first(ps.shader.input.size()),
      LocalIndices, ps.uniform,
      target,       depth};
  for (size_t t = 0; t < mesh.indices.size(); t += TriangleSize)
  {
    for (size_t v = 0; v < TriangleSize; ++v)
    {
      const auto Index = mesh.indices[t + v];
      const size_t Slot = Index & (CacheSize - 1);
      if (tags[Slot] != Index)
      {
        vertexJob.first = Index;
        vertexJob.outputFirst = Slot;
        vs.shader.execute(vertexJob);
        tags[Slot] = Index;
        ++context.cacheStats.misses;
      }
      else
      {
        ++context.cacheStats.hits;
      }
      // 同一三角形内のキャッシュ衝突でも先行頂点が上書きされない。
      for (size_t a = 0; a < vs.shader.output.size(); ++a)
      {
        if (write[a])
        {
          const auto Size = vs.shader.output[a].size;
          std::memcpy(write[a] + (CacheSize + v) * Size, write[a] + Slot * Size,
                      Size);
        }
      }
    }
    ps.shader.execute(Raster);
  }
  return DrawResult::Success;
}

DrawResult Draw(const Mesh& mesh, BoundVertexShader vs, BoundPixelShader ps,
                Framebuffer& target, DepthBuffer* depth)
{
  static std::array<std::byte, 8192> workspace;
  static RenderContext context{workspace};
  return Draw(context, mesh, vs, ps, target, depth);
}
}  // namespace usoralis
