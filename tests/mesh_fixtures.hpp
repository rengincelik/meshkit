#pragma once
// Testler arası paylaşılan küçük mesh fixture'ları.
#include <array>
#include <cstdint>
#include <vector>

#include "meshkit/mesh/triangle_mesh.hpp"

namespace meshkit::testing {

using P = std::array<double, 3>;
using Tri = std::array<P, 3>;

// STL gibi üçgen çorbası: her üçgen kendi 3 vertex'ini taşır.
inline TriangleMesh soup(const std::vector<Tri>& tris) {
    TriangleMesh m;
    for (const Tri& t : tris) {
        const auto base = static_cast<std::uint32_t>(m.vertices.size());
        for (const P& p : t) m.vertices.emplace_back(p[0], p[1], p[2]);
        m.faces.push_back({base, base + 1, base + 2});
    }
    return m;
}

// Dış normale bakan (CCW) birim küp, 12 üçgen
inline std::vector<Tri> cubeTris() {
    const P v[8] = {{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0},
                    {0, 0, 1}, {1, 0, 1}, {1, 1, 1}, {0, 1, 1}};
    const int f[12][3] = {{0, 3, 2}, {0, 2, 1}, {4, 5, 6}, {4, 6, 7}, {0, 1, 5}, {0, 5, 4},
                          {3, 7, 6}, {3, 6, 2}, {0, 4, 7}, {0, 7, 3}, {1, 2, 6}, {1, 6, 5}};
    std::vector<Tri> out;
    for (const auto& face : f) out.push_back({v[face[0]], v[face[1]], v[face[2]]});
    return out;
}

// Dış normale bakan köşeli tetrahedron: hacim 1/6, alan 3/2 + sqrt(3)/2
inline std::vector<Tri> tetraTris() {
    const P v[4] = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    const int f[4][3] = {{0, 2, 1}, {0, 1, 3}, {0, 3, 2}, {1, 2, 3}};
    std::vector<Tri> out;
    for (const auto& face : f) out.push_back({v[face[0]], v[face[1]], v[face[2]]});
    return out;
}

inline std::vector<Tri> transformedTris(std::vector<Tri> tris, double scale, double offset) {
    for (Tri& t : tris)
        for (P& p : t)
            for (double& c : p) c = c * scale + offset;
    return tris;
}

// Tüm yüzlerin yönünü ters çevirir (normaller içe bakar)
inline std::vector<Tri> flippedTris(std::vector<Tri> tris) {
    for (Tri& t : tris) std::swap(t[1], t[2]);
    return tris;
}

} // namespace meshkit::testing
