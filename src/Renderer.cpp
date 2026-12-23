#include <usoralis/Renderer.hpp>

#include <algorithm>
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
/// @brief 最終行の末尾まで要素が存在するか、乗算のオーバーフローなしに調べる。
bool FitsTarget(size_t size, int width, int height, size_t stride)
{
  if (width <= 0 || height <= 0)
  {
    return false;
  }
  const auto Width = static_cast<size_t>(width);
  if (stride < Width || size < Width)
  {
    return false;
  }
  return static_cast<size_t>(height - 1) <= (size - Width) / stride;
}
/// @brief オーバーフローさせずビューポートとビューの交差を求める。
detail::RasterRegion MakeRegion(const detail::RenderTarget& target,
                                const Viewport& viewport)
{
  const auto Clamp = [](int64_t value, int limit)
  {
    return static_cast<int>(std::clamp<int64_t>(value, 0, limit));
  };
  return {
      viewport.x,
      viewport.y,
      viewport.width,
      viewport.height,
      {Clamp(viewport.x, target.width),
       Clamp(static_cast<int64_t>(viewport.x) + viewport.width, target.width),
       Clamp(viewport.y, target.height),
       Clamp(static_cast<int64_t>(viewport.y) + viewport.height,
             target.height)}};
}
/// @brief Draw単位で非既定の深度比較を選択する。
detail::DepthPredicate SelectDepthCompare(DepthCompare compare)
{
  switch (compare)
  {
    case DepthCompare::Never:
      return [](const uint16_t*, uint16_t)
      {
        return false;
      };
    case DepthCompare::Less:
      return [](const uint16_t* stored, uint16_t value)
      {
        return value < *stored;
      };
    case DepthCompare::LessEqual:
      return [](const uint16_t* stored, uint16_t value)
      {
        return value <= *stored;
      };
    case DepthCompare::Equal:
      return [](const uint16_t* stored, uint16_t value)
      {
        return value == *stored;
      };
    case DepthCompare::NotEqual:
      return [](const uint16_t* stored, uint16_t value)
      {
        return value != *stored;
      };
    case DepthCompare::GreaterEqual:
      return [](const uint16_t* stored, uint16_t value)
      {
        return value >= *stored;
      };
    case DepthCompare::Greater:
      return [](const uint16_t* stored, uint16_t value)
      {
        return value > *stored;
      };
    case DepthCompare::Always:
      return [](const uint16_t*, uint16_t)
      {
        return true;
      };
  }
  return nullptr;
}
}  // namespace

DrawResult detail::DrawAccess::Prepare(Pipeline& pipeline, BoundVertexShader vs,
                                       BoundShader<PixelDesc> ps)
{
  pipeline.ready_ = false;
  if (vs.shader.input.size() > MaxAttributes ||
      vs.shader.output.size() > MaxAttributes ||
      ps.shader.input.size() > MaxAttributes)
  {
    return DrawResult::InvalidAttribute;
  }

  auto& slots = pipeline.slots_;
  auto desc = [](const detail::AttributeDesc& a) -> const detail::AttributeDesc&
  {
    return a;
  };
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
  pipeline.vertex_ = vs.shader;
  pipeline.pixel_ = ps.shader;
  pipeline.position_ = Position;
  pipeline.requiredBytes_ = used;
  pipeline.ready_ = true;
  return DrawResult::Success;
}

DrawResult BindMesh(MeshBinding& binding, const Pipeline& pipeline,
                    const Mesh& mesh)
{
  binding.ready_ = false;
  if (!pipeline.ready_)
  {
    return DrawResult::InvalidAttribute;
  }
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
  auto streamDesc = [](const Stream& s) -> const detail::AttributeDesc&
  {
    return s.desc;
  };
  for (size_t i = 0; i < pipeline.vertex_.input.size(); ++i)
  {
    const auto Slot =
        Find(mesh.attributes, pipeline.vertex_.input[i], streamDesc);
    if (Slot == mesh.attributes.size())
    {
      return DrawResult::InvalidAttribute;
    }
    binding.input_[i] = mesh.attributes[Slot];
    if (binding.input_[i].count < mesh.vertexCount ||
        (mesh.vertexCount && !binding.input_[i].data))
    {
      return DrawResult::InvalidMesh;
    }
  }

  binding.indices_ = mesh.indices;
  binding.vertexInputs_ = pipeline.vertex_.input;
  binding.ready_ = true;
  return DrawResult::Success;
}

DrawResult detail::DrawAccess::Execute(
    RenderContext& context, const Pipeline& pipeline,
    const MeshBinding& binding, BoundVertexShader vs, BoundShader<PixelDesc> ps,
    const RenderTarget& target, const DepthBufferView* depth,
    const std::optional<Viewport>& viewport, DepthState depthState)
{
  context.cacheStats = {};
  if (!FitsTarget(target.size, target.width, target.height, target.stride) ||
      (depth &&
       (depth->width != target.width || depth->height != target.height ||
        !FitsTarget(depth->pixels.size(), depth->width, depth->height,
                    depth->stride))))
  {
    return DrawResult::InvalidTarget;
  }
  if (viewport && (viewport->width <= 0 || viewport->height <= 0))
  {
    return DrawResult::InvalidViewport;
  }
  const auto Compare = SelectDepthCompare(depthState.compare);
  if (!Compare)
  {
    return DrawResult::InvalidDepthState;
  }
  if (depthState.compare == DepthCompare::Always && !depthState.write)
  {
    depth = nullptr;
  }
  const bool DefaultDepth =
      !depth || (depthState.compare == DepthCompare::Less && depthState.write);
  const detail::DepthOperation DepthOp{DefaultDepth ? nullptr : Compare,
                                       depthState.write};
  // 同じシェーダーのUniformのみ差し替え可能。
  if (!pipeline.ready_ || !binding.ready_ ||
      binding.vertexInputs_.data() != pipeline.vertex_.input.data() ||
      binding.vertexInputs_.size() != pipeline.vertex_.input.size() ||
      pipeline.vertex_.execute != vs.shader.execute ||
      pipeline.pixel_.execute != ps.shader.execute)
  {
    return DrawResult::InvalidAttribute;
  }
  if (pipeline.requiredBytes_ > context.workspace.size())
  {
    return DrawResult::InsufficientWorkspace;
  }
  const auto Region = viewport
                          ? MakeRegion(target, *viewport)
                          : detail::FullRegion(target.width, target.height);
  if (Region.bounds.x0 >= Region.bounds.x1 ||
      Region.bounds.y0 >= Region.bounds.y1)
  {
    return DrawResult::Success;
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
  detail::VertexJob vertexJob{
      std::span(binding.input_).first(pipeline.vertex_.input.size()),
      std::span(write).first(pipeline.vertex_.output.size()), 1, vs.uniform};
  const detail::RasterJob Raster{
      Clip,         std::span(varying).first(pipeline.pixel_.input.size()),
      LocalIndices, ps.uniform,
      target,       Region,
      depth,        DepthOp,
      depthState};
  for (size_t t = 0; t < binding.indices_.size(); t += TriangleSize)
  {
    for (size_t v = 0; v < TriangleSize; ++v)
    {
      const auto Index = binding.indices_[t + v];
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

}  // namespace usoralis
