#include "meshkit/analysis/slice.hpp"

#include <cmath>
#include <cstdint>
#include <unordered_map>

namespace meshkit {

namespace {

double component(const Vec3d& p, Axis axis) {
    return axis == Axis::X ? p.x : axis == Axis::Y ? p.y : p.z;
}

Point2 project(const Vec3d& p, Axis axis) {
    switch (axis) {
        case Axis::X: return {p.y, p.z};
        case Axis::Y: return {p.z, p.x};
        case Axis::Z: break;
    }
    return {p.x, p.y};
}

// Bir kesişim noktası = düzlemin kestiği bir kenar. En fazla iki komşusu olabilir.
struct Node {
    Point2 point;
    std::array<std::uint32_t, 2> next{};
    int degree = 0;
    bool visited = false;
};

bool samePoint(const Point2& a, const Point2& b, double tol) {
    return std::abs(a.u - b.u) <= tol && std::abs(a.v - b.v) <= tol;
}

} // namespace

Result<std::vector<Outline>> sliceMesh(const TriangleMesh& mesh, const MeshTopology& topology,
                                       Axis axis, double offset,
                                       SliceTrace* trace) {
    if (trace) *trace = {};
    if (!std::isfinite(offset)) {
        return tl::unexpected(Error{ErrorCode::InvalidArgument, "slice offset must be finite"});
    }

    auto position = [&](std::uint32_t welded) -> const Vec3d& {
        return mesh.vertices[topology.representative[welded]];
    };
    auto distance = [&](std::uint32_t welded) { return component(position(welded), axis) - offset; };

    std::vector<Node> nodes;
    std::unordered_map<std::uint32_t, std::uint32_t> nodeOfEdge;
    // Noktalar kenar indeksiyle eşleştirilir, koordinatla değil: tolerans gerekmez.
    auto nodeFor = [&](std::uint32_t edge) {
        const auto [it, inserted] =
            nodeOfEdge.try_emplace(edge, static_cast<std::uint32_t>(nodes.size()));
        if (inserted) {
            const auto [a, b] = topology.edges[edge];
            const double da = distance(a);
            const double db = distance(b);
            const double t = da / (da - db);   // da ve db farklı tarafta, payda sıfır olamaz
            const Vec3d p = position(a) + (position(b) - position(a)) * t;
            nodes.push_back(Node{project(p, axis)});
            if (trace) trace->crossings.push_back({edge, da, db, p});
        }
        return it->second;
    };

    const Error open{ErrorCode::MalformedFile,
                     "slice outline does not close: the plane crosses a hole or a non-manifold edge"};

    bool branches = false;   // bir noktaya ikiden fazla parça geldi
    for (std::uint32_t f = 0; f < topology.faces.size(); ++f) {
        if (topology.isCollapsed(f)) continue;
        std::array<std::uint32_t, 2> ends{};
        int crossings = 0;
        for (int k = 0; k < 3; ++k) {
            const std::uint32_t edge = topology.faceEdges[f][static_cast<std::size_t>(k)];
            const auto [a, b] = topology.edges[edge];
            if ((distance(a) >= 0.0) != (distance(b) >= 0.0)) {
                ends[static_cast<std::size_t>(crossings++)] = nodeFor(edge);
            }
        }
        if (crossings != 2) continue;   // üçgen tamamen bir tarafta
        if (trace) trace->segments.push_back({f, ends});
        for (int k = 0; k < 2; ++k) {
            Node& n = nodes[ends[static_cast<std::size_t>(k)]];
            if (n.degree == 2) {
                if (!trace) return tl::unexpected(open);
                branches = true;   // izlerken kalan parçalar da toplanır
                continue;
            }
            n.next[static_cast<std::size_t>(n.degree++)] = ends[static_cast<std::size_t>(1 - k)];
        }
    }

    if (branches) return tl::unexpected(open);
    for (const Node& n : nodes) {
        if (n.degree != 2) return tl::unexpected(open);
    }

    std::vector<Outline> outlines;
    const double tol = topology.weldTolerance;
    for (std::uint32_t start = 0; start < nodes.size(); ++start) {
        if (nodes[start].visited) continue;
        Outline outline;
        std::vector<std::uint32_t> loop;   // yalnızca trace için
        std::uint32_t previous = start;
        std::uint32_t current = start;
        do {
            Node& n = nodes[current];
            n.visited = true;
            if (trace) loop.push_back(current);
            // Düzlem bir vertex'ten geçince farklı kenarlar aynı noktayı verir.
            if (outline.empty() || !samePoint(outline.back(), n.point, tol)) {
                outline.push_back(n.point);
            }
            const std::uint32_t next = n.next[0] != previous || current == start ? n.next[0] : n.next[1];
            previous = current;
            current = next;
        } while (current != start && !nodes[current].visited);

        if (outline.size() > 1 && samePoint(outline.front(), outline.back(), tol)) outline.pop_back();
        if (outline.size() >= 3) {
            outlines.push_back(std::move(outline));
            if (trace) trace->loops.push_back(std::move(loop));
        }
    }
    return outlines;
}

} // namespace meshkit
