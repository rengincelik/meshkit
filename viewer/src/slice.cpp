#include "meshkit/viewer/slice.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace meshkit::viewer {

Slice sliceModel(const Model& model, Axis axis, double value, bool fraction) {
    const TriangleMesh& mesh = model.mesh;
    const MeshTopology& topo = model.topology;
    Slice out;

    double lo = std::numeric_limits<double>::infinity();
    double hi = -lo;
    for (const auto& face : mesh.faces) {
        for (std::uint32_t v : face) {
            const Vec3d& p = mesh.vertices[v];
            const double c = axis == Axis::X ? p.x : axis == Axis::Y ? p.y : p.z;
            lo = std::min(lo, c);
            hi = std::max(hi, c);
        }
    }
    if (lo <= hi) {
        out.min = lo;
        out.max = hi;
    }
    out.offset = fraction ? out.min + value * (out.max - out.min) : value;

    SliceTrace trace;
    const auto outlines = sliceMesh(mesh, topo, axis, out.offset, &trace);
    if (!outlines) out.error = outlines.error().message;

    for (const auto& c : trace.crossings) {
        out.points.insert(out.points.end(), {c.point.x, c.point.y, c.point.z});
        out.edgeVertices.insert(out.edgeVertices.end(), {topo.edges[c.edge].a, topo.edges[c.edge].b});
        out.distances.insert(out.distances.end(), {c.da, c.db});
    }

    std::vector<std::uint32_t> degree(trace.crossings.size(), 0);
    for (const auto& s : trace.segments) {
        out.segmentFaces.push_back(s.face);
        for (std::uint32_t end : s.ends) {
            out.segmentPoints.push_back(end);
            ++degree[end];
        }
    }
    for (std::uint32_t i = 0; i < degree.size(); ++i) {
        if (degree[i] != 2) out.openPoints.push_back(i);
    }

    out.loopOffsets.push_back(0);
    if (!outlines) return out;
    for (std::size_t i = 0; i < outlines->size(); ++i) {
        const Outline& outline = (*outlines)[i];
        double area = 0.0;
        double length = 0.0;
        for (std::size_t k = 0; k < outline.size(); ++k) {
            const Point2& a = outline[k];
            const Point2& b = outline[(k + 1) % outline.size()];
            area += a.u * b.v - b.u * a.v;
            length += std::hypot(b.u - a.u, b.v - a.v);
        }
        out.loopAreas.push_back(std::abs(area) / 2.0);
        out.loopLengths.push_back(length);
        out.loopPoints.insert(out.loopPoints.end(), trace.loops[i].begin(), trace.loops[i].end());
        out.loopOffsets.push_back(static_cast<std::uint32_t>(out.loopPoints.size()));
    }
    return out;
}

} // namespace meshkit::viewer
