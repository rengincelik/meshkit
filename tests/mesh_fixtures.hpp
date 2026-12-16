#pragma once
// Testler arası paylaşılan küçük mesh fixture'ları.
#include <array>
#include <cmath>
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

inline std::vector<Tri> translatedTris(std::vector<Tri> tris, double dx, double dy, double dz) {
    for (Tri& t : tris) {
        for (P& p : t) {
            p[0] += dx;
            p[1] += dy;
            p[2] += dz;
        }
    }
    return tris;
}

// z = 0 düzleminde n x n kareden oluşan düz plaka (2 n^2 üçgen, +z'ye bakar). Kapalı değil:
// 4 n boundary kenarı vardır.
inline std::vector<Tri> plateTris(int n) {
    std::vector<Tri> out;
    for (int i = 0; i < n; ++i) {
        for (int j = 0; j < n; ++j) {
            const double x = i, y = j;
            out.push_back(Tri{P{x, y, 0}, P{x + 1, y, 0}, P{x + 1, y + 1, 0}});
            out.push_back(Tri{P{x, y, 0}, P{x + 1, y + 1, 0}, P{x, y + 1, 0}});
        }
    }
    return out;
}

// Simit (torus): n adım ana çember, m adım tüp kesiti, ana yarıçap R, tüp yarıçapı r.
// Kapalı, manifold, tutarlı ve dışa yönlü. Euler karakteristiği 0, hacmi (ayrıklaştırma
// payıyla) 2 pi^2 R r^2'ye yakındır. Köşe konumları her (i, j) için bir kez hesaplanır,
// komşu üçgenler bitsel aynı koordinatı paylaşır.
inline std::vector<Tri> torusTris(int n, int m, double R, double r) {
    const double twoPi = 2.0 * std::acos(-1.0);
    auto pos = [&](int i, int j) {
        const double u = twoPi * (i % n) / n;
        const double v = twoPi * (j % m) / m;
        return P{(R + r * std::cos(v)) * std::cos(u), (R + r * std::cos(v)) * std::sin(u), r * std::sin(v)};
    };
    std::vector<Tri> out;
    for (int i = 0; i < n; ++i) {
        for (int j = 0; j < m; ++j) {
            const P a = pos(i, j), b = pos(i + 1, j), c = pos(i + 1, j + 1), d = pos(i, j + 1);
            out.push_back(Tri{a, b, c});
            out.push_back(Tri{a, c, d});
        }
    }
    return out;
}

} // namespace meshkit::testing
