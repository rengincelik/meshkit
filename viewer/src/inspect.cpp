#include "meshkit/viewer/inspect.hpp"

#include <algorithm>
#include <limits>

namespace meshkit::viewer {
namespace {

const Vec3d& weldedPosition(const Model& m, std::uint32_t w) {
    return m.mesh.vertices[m.topology.representative[w]];
}

double segmentDistance2(const Vec3d& p, const Vec3d& a, const Vec3d& b) {
    const Vec3d ab = b - a;
    const double len2 = dot(ab, ab);
    const double t = len2 > 0.0 ? std::clamp(dot(p - a, ab) / len2, 0.0, 1.0) : 0.0;
    const Vec3d d = p - (a + ab * t);
    return dot(d, d);
}

Vec3d toModel(const Model& m, const Vec3d& p) {
    return p + Vec3d{m.origin[0], m.origin[1], m.origin[2]};
}

} // namespace

std::optional<FaceInfo> inspectFace(const Model& model, std::uint32_t face) {
    if (face >= model.mesh.faces.size()) return std::nullopt;
    FaceInfo info;
    info.id = face;
    info.rawVertices = model.mesh.faces[face];
    info.vertices = model.topology.faces[face];
    for (std::size_t k = 0; k < 3; ++k) info.corners[k] = model.mesh.vertices[info.rawVertices[k]];
    info.collapsed = model.topology.isCollapsed(face);
    if (!info.collapsed) {
        const auto& e = model.topology.faceEdges[face];
        info.edges.assign(e.begin(), e.end());
    }
    const Vec3d n = cross(info.corners[1] - info.corners[0], info.corners[2] - info.corners[0]);
    const double length = norm(n);
    info.area = 0.5 * length;
    if (length > 0.0) info.normal = n * (1.0 / length);
    return info;
}

std::optional<EdgeInfo> inspectEdge(const Model& model, std::uint32_t edge) {
    const MeshTopology& topo = model.topology;
    if (edge >= topo.edgeCount()) return std::nullopt;
    EdgeInfo info;
    info.id = edge;
    info.vertices = {topo.edges[edge].a, topo.edges[edge].b};
    for (std::size_t k = 0; k < 2; ++k) {
        info.rawVertices[k] = topo.representative[info.vertices[k]];
        info.ends[k] = weldedPosition(model, info.vertices[k]);
    }
    info.length = norm(info.ends[1] - info.ends[0]);
    info.kind = topo.edgeKind(edge);
    const auto uses = topo.usesOf(edge);
    info.uses.assign(uses.begin(), uses.end());
    return info;
}

std::optional<VertexInfo> inspectVertex(const Model& model, std::uint32_t vertex) {
    const MeshTopology& topo = model.topology;
    if (vertex >= topo.weldedVertexCount()) return std::nullopt;
    VertexInfo info;
    info.id = vertex;
    info.rawVertex = topo.representative[vertex];
    info.position = weldedPosition(model, vertex);
    for (std::size_t i = 0; i < topo.weldedIndex.size(); ++i) {
        if (topo.weldedIndex[i] == vertex) info.rawCopies.push_back(static_cast<std::uint32_t>(i));
    }
    for (std::size_t f = 0; f < topo.faces.size(); ++f) {
        const auto& w = topo.faces[f];
        if (w[0] == vertex || w[1] == vertex || w[2] == vertex) {
            info.faces.push_back(static_cast<std::uint32_t>(f));
        }
    }
    for (std::size_t e = 0; e < topo.edges.size(); ++e) {
        if (topo.edges[e].a == vertex || topo.edges[e].b == vertex) {
            info.edges.push_back(static_cast<std::uint32_t>(e));
        }
    }
    return info;
}

std::optional<std::uint32_t> findEdge(const Model& model, std::uint32_t a, std::uint32_t b) {
    if (a > b) std::swap(a, b);
    const auto& edges = model.topology.edges;
    for (std::size_t e = 0; e < edges.size(); ++e) {
        if (edges[e].a == a && edges[e].b == b) return static_cast<std::uint32_t>(e);
    }
    return std::nullopt;
}

std::optional<std::uint32_t> nearestEdge(const Model& model, std::uint32_t face, const Vec3d& point) {
    const auto info = inspectFace(model, face);
    if (!info) return std::nullopt;
    const Vec3d p = toModel(model, point);
    std::optional<std::uint32_t> best;
    double bestD2 = std::numeric_limits<double>::infinity();
    for (std::uint32_t edge : info->edges) {
        const auto& e = model.topology.edges[edge];
        const double d2 = segmentDistance2(p, weldedPosition(model, e.a), weldedPosition(model, e.b));
        if (d2 < bestD2) {
            best = edge;
            bestD2 = d2;
        }
    }
    return best;
}

std::optional<std::uint32_t> nearestVertex(const Model& model, std::uint32_t face, const Vec3d& point) {
    const auto info = inspectFace(model, face);
    if (!info) return std::nullopt;
    const Vec3d p = toModel(model, point);
    std::size_t best = 0;
    for (std::size_t k = 1; k < 3; ++k) {
        if (norm(info->corners[k] - p) < norm(info->corners[best] - p)) best = k;
    }
    return info->vertices[best];
}

} // namespace meshkit::viewer
