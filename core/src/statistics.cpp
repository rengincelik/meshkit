#include "meshkit/analysis/statistics.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <string>

namespace meshkit {
namespace {

constexpr std::size_t kChunk = std::size_t{1} << 16;   // iptal/ilerleme kontrol aralığı (yüz)

// Neumaier telafili toplama: milyonlarca terimde yuvarlama hatasını sınırlar.
class NeumaierSum {
public:
    void add(double x) {
        const double t = sum_ + x;
        if (std::abs(sum_) >= std::abs(x)) {
            comp_ += (sum_ - t) + x;
        } else {
            comp_ += (x - t) + sum_;
        }
        sum_ = t;
    }
    double value() const { return sum_ + comp_; }

private:
    double sum_ = 0.0;
    double comp_ = 0.0;
};

} // namespace

Result<AnalysisResult> StatisticsAnalysis::run(const AnalysisContext& ctx) const {
    const auto t0 = std::chrono::steady_clock::now();
    const TriangleMesh& mesh = ctx.mesh;
    const MeshTopology& topo = ctx.topology;
    const std::size_t nFaces = mesh.faces.size();

    if (nFaces == 0) return fail(ErrorCode::EmptyMesh, "Mesh has no faces");
    if (topo.faces.size() != nFaces || topo.weldedIndex.size() != mesh.vertices.size()) {
        return fail(ErrorCode::Internal, "Topology does not belong to this mesh");
    }

    const double total = 2.0 * static_cast<double>(nFaces);
    auto tick = [&](std::size_t pass, std::size_t i) -> bool {
        if (i % kChunk != 0) return true;
        if (ctx.cancelled()) return false;
        ctx.reportProgress((static_cast<double>(pass) * static_cast<double>(nFaces) +
                            static_cast<double>(i)) / total);
        return true;
    };
    auto cancelled = [] { return fail(ErrorCode::Cancelled, "Statistics cancelled"); };

    // --- geçiş 1: bbox (yalnızca yüzlerin kullandığı vertex'ler) ---
    Vec3d lo = mesh.vertices[mesh.faces[0][0]];
    Vec3d hi = lo;
    for (std::size_t f = 0; f < nFaces; ++f) {
        if (!tick(0, f)) return cancelled();
        for (std::uint32_t idx : mesh.faces[f]) {
            const Vec3d& v = mesh.vertices[idx];
            lo = {std::min(lo.x, v.x), std::min(lo.y, v.y), std::min(lo.z, v.z)};
            hi = {std::max(hi.x, v.x), std::max(hi.y, v.y), std::max(hi.z, v.z)};
        }
    }
    const Vec3d center = (lo + hi) * 0.5;

    // --- geçiş 2: yüzey alanı + işaretli hacim ---
    NeumaierSum area, volume6;   // volume6: altı katı (dot(a, cross(b, c)) toplamı)
    for (std::size_t f = 0; f < nFaces; ++f) {
        if (!tick(1, f)) return cancelled();
        const auto& tri = mesh.faces[f];
        const Vec3d a = mesh.vertices[tri[0]] - center;
        const Vec3d b = mesh.vertices[tri[1]] - center;
        const Vec3d c = mesh.vertices[tri[2]] - center;
        const Vec3d n = cross(b - a, c - a);
        area.add(0.5 * norm(n));
        volume6.add(dot(a, cross(b, c)));
    }
    ctx.reportProgress(1.0);

    // --- kenar sınıflandırması: hacim güvenilir mi? ---
    std::size_t boundary = 0, nonManifold = 0, inconsistent = 0;
    for (std::uint32_t e = 0; e < topo.edgeCount(); ++e) {
        switch (topo.edgeKind(e)) {
            case EdgeKind::Boundary: ++boundary; break;
            case EdgeKind::NonManifold: ++nonManifold; break;
            case EdgeKind::InconsistentWinding: ++inconsistent; break;
            case EdgeKind::Interior: break;
        }
    }
    const bool reliable =
        topo.edgeCount() > 0 && boundary == 0 && nonManifold == 0 && inconsistent == 0;

    AnalysisResult result;
    result.analysisName = name();

    auto metric = [&](const char* n, double v, const char* unit) {
        result.metrics.push_back({n, v, unit});
    };
    constexpr const char* kLen = "model_units";
    metric("face_count", static_cast<double>(nFaces), "count");
    metric("vertex_count", static_cast<double>(mesh.vertexCount()), "count");
    metric("welded_vertex_count", static_cast<double>(topo.weldedVertexCount()), "count");
    metric("edge_count", static_cast<double>(topo.edgeCount()), "count");
    metric("bbox_min_x", lo.x, kLen);
    metric("bbox_min_y", lo.y, kLen);
    metric("bbox_min_z", lo.z, kLen);
    metric("bbox_max_x", hi.x, kLen);
    metric("bbox_max_y", hi.y, kLen);
    metric("bbox_max_z", hi.z, kLen);
    metric("bbox_size_x", hi.x - lo.x, kLen);
    metric("bbox_size_y", hi.y - lo.y, kLen);
    metric("bbox_size_z", hi.z - lo.z, kLen);
    metric("bbox_diagonal", norm(hi - lo), kLen);
    metric("surface_area", area.value(), "model_units^2");

    if (reliable) {
        const double signedVolume = volume6.value() / 6.0;
        metric("signed_volume", signedVolume, "model_units^3");
        if (signedVolume < 0.0) {
            result.issues.push_back(
                {"negative_volume", Severity::Warning,
                 "Signed volume is negative: face winding likely points inward "
                 "(normals face the inside of the solid).",
                 {}});
        }
    } else {
        std::string why;
        auto add = [&](std::size_t n, const char* what) {
            if (n == 0) return;
            if (!why.empty()) why += ", ";
            why += std::to_string(n) + " " + what;
        };
        add(boundary, "boundary edge(s)");
        add(nonManifold, "non-manifold edge(s)");
        add(inconsistent, "edge(s) with inconsistent winding");
        if (why.empty()) why = "no usable edges";
        result.issues.push_back(
            {"volume_unreliable", Severity::Warning,
             "Volume not reported: the mesh must be closed and consistently oriented (" + why + ").",
             {}});
    }

    result.status = result.issues.empty() ? AnalysisStatus::Passed : AnalysisStatus::Warnings;
    result.elapsedSeconds =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    return result;
}

} // namespace meshkit
