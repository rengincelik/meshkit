#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "meshkit/math/vec3.hpp"

namespace meshkit {

// Ham üçgen mesh. Importer'ın verdiği haliyle saklanır, sonradan değiştirilmez.
// STL için her üçgen kendi 3 vertex'ini taşır (vertex paylaşımı yok); birleştirme
// (welding) ileride türetilmiş topoloji olarak MeshTopology içinde yapılacak.
struct TriangleMesh {
    std::vector<Vec3d> vertices;
    std::vector<std::array<std::uint32_t, 3>> faces;

    std::size_t faceCount() const { return faces.size(); }
    std::size_t vertexCount() const { return vertices.size(); }
};

} // namespace meshkit
