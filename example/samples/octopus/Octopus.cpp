#include "Octopus.hpp"

#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>

namespace samples::octopus
{
uint16_t Mesh::AddVertex(Vertex vertex)
{
  if (vertexCount >= MaxVertices)
  {
    full = true;
    return 0;
  }
  const auto index = static_cast<uint16_t>(vertexCount++);
  positions[index] = vertex.position;
  normals[index] = vertex.normal;
  colors[index] = vertex.color;
  influences[index] = {vertex.bone0, vertex.bone1, vertex.weight};
  return index;
}

void Mesh::AddTriangle(uint16_t a, uint16_t b, uint16_t c)
{
  if (indexCount + 3 > MaxIndices || a >= vertexCount || b >= vertexCount ||
      c >= vertexCount)
  {
    full = true;
    return;
  }
  indices[indexCount++] = a;
  indices[indexCount++] = b;
  indices[indexCount++] = c;
}

Vertex Mesh::At(size_t index) const
{
  const auto weight = influences[index];
  return {positions[index], normals[index], colors[index],
          weight.bone0,     weight.bone1,   weight.weight};
}

std::array<Stream, 4> Mesh::Streams() const
{
  return {SoA("position", positions), SoA("normal", normals),
          SoA("color", colors), SoA("influences", influences)};
}

usoralis::Mesh Mesh::View(std::span<const Stream> streams) const
{
  return {streams, std::span{indices}.first(indexCount), vertexCount};
}

glm::mat4 ViewProjection(int width, int height)
{
  const float aspect =
      static_cast<float>(std::max(width, 1)) / std::max(height, 1);
  const float halfX = std::max(1.78f, 1.43f * aspect);
  const float halfY = halfX / aspect;
  const glm::mat4 Projection =
      glm::orthoRH_NO(-halfX, halfX, -halfY, halfY, .2f, 10.0f);
  return Projection * glm::lookAtRH(Vec3{.47f, 3.35f, 3.80f}, Vec3{0, .34f, 0},
                                    Vec3{0, 1, 0});
}
}  // namespace samples::octopus
