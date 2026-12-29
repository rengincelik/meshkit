#include "meshkit/analysis/classify.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <utility>

namespace meshkit {
namespace {

// Union-find (ayrık kümeler): hangi yüzler aynı bağlı parçada?
class DisjointSets {
public:
    explicit DisjointSets(std::size_t n) : parent_(n), size_(n, 1) {
        std::iota(parent_.begin(), parent_.end(), std::uint32_t{0});
    }

    std::uint32_t find(std::uint32_t x) {
        while (parent_[x] != x) {
            parent_[x] = parent_[parent_[x]];   // yolu kısalt
            x = parent_[x];
        }
        return x;
    }

    void unite(std::uint32_t a, std::uint32_t b) {
        a = find(a);
        b = find(b);
        if (a == b) return;
        if (size_[a] < size_[b]) std::swap(a, b);
        parent_[b] = a;
        size_[a] += size_[b];
    }

private:
    std::vector<std::uint32_t> parent_;
    std::vector<std::uint32_t> size_;
};

} // namespace

bool isDegenerateFace(const TriangleMesh& mesh, const MeshTopology& topology, std::uint32_t face,
                      double ratio) {
    if (topology.isCollapsed(face)) return true;
    const Vec3d& a = mesh.vertices[mesh.faces[face][0]];
    const Vec3d& b = mesh.vertices[mesh.faces[face][1]];
    const Vec3d& c = mesh.vertices[mesh.faces[face][2]];
    const Vec3d e1 = b - a, e2 = c - a, e3 = c - b;
    const double longest2 = std::max({dot(e1, e1), dot(e2, e2), dot(e3, e3)});
    // longest2 == 0 ise cross de 0'dır, koşul sağlanmaz, üçgen çökmüş sayılır.
    return !(norm(cross(e1, e2)) > ratio * longest2);
}

Components connectedComponents(const MeshTopology& topology) {
    const std::size_t nFaces = topology.faces.size();
    DisjointSets sets(nFaces);
    for (std::size_t i = 0; i < topology.edgeCount(); ++i) {
        const auto uses = topology.usesOf(static_cast<std::uint32_t>(i));
        for (std::size_t k = 1; k < uses.size(); ++k) sets.unite(uses[0].face, uses[k].face);
    }
    Components result;
    result.ofFace.assign(nFaces, Components::kNone);
    std::vector<std::uint32_t> label(nFaces, Components::kNone);   // küme kökü -> parça
    for (std::size_t f = 0; f < nFaces; ++f) {
        const auto face = static_cast<std::uint32_t>(f);
        if (topology.isCollapsed(face)) continue;
        std::uint32_t& id = label[sets.find(face)];
        if (id == Components::kNone) id = static_cast<std::uint32_t>(result.count++);
        result.ofFace[f] = id;
    }
    return result;
}

} // namespace meshkit
