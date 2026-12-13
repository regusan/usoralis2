#include <usoralis/Renderer.hpp>

#include <cstring>
#include <limits>

namespace usoralis
{
namespace
{
constexpr size_t CacheSize = Pipeline::CacheSize;
constexpr size_t TriangleSize = 3;
constexpr size_t MaxAttributes = Pipeline::MaxAttributes;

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

DrawResult PreparePipeline(Pipeline& pipeline, const Mesh& mesh,
                           BoundVertexShader vs, BoundPixelShader ps)
{
  pipeline.ready_ = false;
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

  auto& input = pipeline.input_;
  auto& slots = pipeline.slots_;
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
  constexpr auto Invalid = std::numeric_limits<size_t>::max();
  auto& offsets = pipeline.offsets_;
  offsets.fill(Invalid);
  size_t used = 0;
  auto allocate = [&](size_t slot)
  {
    if (offsets[slot] != Invalid)
    {
      return true;
    }
    const auto Size = vs.shader.output[slot].size;
    if (!Size || Size > (Invalid - used) / (CacheSize + TriangleSize))
    {
      return false;
    }
    offsets[slot] = used;
    used += Size * (CacheSize + TriangleSize);
    return true;
  };
  if (!allocate(Position))
  {
    return DrawResult::InvalidAttribute;
  }
  for (size_t i = 0; i < ps.shader.input.size(); ++i)
  {
    if (!allocate(slots[i]))
    {
      return DrawResult::InvalidAttribute;
    }
  }
  pipeline.indices_ = mesh.indices;
  pipeline.vertex_ = vs.shader;
  pipeline.pixel_ = ps.shader;
  pipeline.position_ = Position;
  pipeline.requiredBytes_ = used;
  pipeline.ready_ = true;
  return DrawResult::Success;
}

DrawResult Draw(RenderContext& context, const Pipeline& pipeline,
                BoundVertexShader vs, BoundPixelShader ps, Framebuffer& target,
                DepthBuffer* depth)
{
  context.cacheStats = {};
  // 同じシェーダーのUniformのみ差し替え可能。
  if (!pipeline.ready_ || pipeline.vertex_.execute != vs.shader.execute ||
      pipeline.pixel_.execute != ps.shader.execute)
  {
    return DrawResult::InvalidAttribute;
  }
  if (pipeline.requiredBytes_ > context.workspace.size())
  {
    return DrawResult::InsufficientWorkspace;
  }
  std::array<Stream, MaxAttributes> varying{};
  std::array<std::byte*, MaxAttributes> write{};
  for (size_t i = 0; i < pipeline.vertex_.output.size(); ++i)
  {
    if (pipeline.offsets_[i] != std::numeric_limits<size_t>::max())
    {
      write[i] = context.workspace.data() + pipeline.offsets_[i];
    }
  }
  for (size_t i = 0; i < pipeline.pixel_.input.size(); ++i)
  {
    const auto Slot = pipeline.slots_[i];
    const auto Attr = pipeline.vertex_.output[Slot];
    varying[i] = {Attr, write[Slot] + Attr.size * CacheSize, TriangleSize};
  }
  if (pipeline.requiredBytes_ > context.peakBytes)
  {
    context.peakBytes = pipeline.requiredBytes_;
  }
  const auto Position = pipeline.position_;
  const auto PositionAttr = pipeline.vertex_.output[Position];
  const Stream Clip{PositionAttr,
                    write[Position] + PositionAttr.size * CacheSize,
                    TriangleSize};

  // 32bitタグによりuint16の全範囲を使用可能。Drawごとに無効化する。
  std::array<uint32_t, CacheSize> tags;
  tags.fill(0xffffffffu);
  constexpr uint16_t LocalIndices[] = {0, 1, 2};
  detail::VertexJob vertexJob{std::span(pipeline.input_).first(pipeline.vertex_.input.size()),
                              std::span(write).first(pipeline.vertex_.output.size()),
                              1, vs.uniform};
  const detail::RasterJob Raster{
      Clip,         std::span(varying).first(pipeline.pixel_.input.size()),
      LocalIndices, ps.uniform,
      target,       depth};
  for (size_t t = 0; t < pipeline.indices_.size(); t += TriangleSize)
  {
    for (size_t v = 0; v < TriangleSize; ++v)
    {
      const auto Index = pipeline.indices_[t + v];
      const size_t Slot = Index & (CacheSize - 1);
      if (tags[Slot] != Index)
      {
        vertexJob.first = Index;
        vertexJob.outputFirst = Slot;
        pipeline.vertex_.execute(vertexJob);
        tags[Slot] = Index;
        ++context.cacheStats.misses;
      }
      else
      {
        ++context.cacheStats.hits;
      }
      // 同一三角形内のキャッシュ衝突でも先行頂点が上書きされない。
      for (size_t a = 0; a < pipeline.vertex_.output.size(); ++a)
      {
        if (write[a])
        {
          const auto Size = pipeline.vertex_.output[a].size;
          std::memcpy(write[a] + (CacheSize + v) * Size, write[a] + Slot * Size,
                      Size);
        }
      }
    }
    pipeline.pixel_.execute(Raster);
  }
  return DrawResult::Success;
}

DrawResult Draw(RenderContext& context, const Mesh& mesh, BoundVertexShader vs,
                BoundPixelShader ps, Framebuffer& target, DepthBuffer* depth)
{
  context.cacheStats = {};
  Pipeline pipeline;
  const auto Result = PreparePipeline(pipeline, mesh, vs, ps);
  if (Result != DrawResult::Success)
  {
    return Result;
  }
  return Draw(context, pipeline, vs, ps, target, depth);
}

DrawResult Draw(const Mesh& mesh, BoundVertexShader vs, BoundPixelShader ps,
                Framebuffer& target, DepthBuffer* depth)
{
  static std::array<std::byte, 8192> workspace;
  static RenderContext context{workspace};
  return Draw(context, mesh, vs, ps, target, depth);
}
}  // namespace usoralis
