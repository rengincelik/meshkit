#include "meshkit/analysis/validation.hpp"

#include "meshkit/analysis/classify.hpp"

#include <algorithm>
#include <chrono>
#include <string>
#include <utility>
#include <vector>

namespace meshkit {
namespace {

constexpr std::size_t kChunk = std::size_t{1} << 16;   // iptal/ilerleme kontrol aralığı

// Bir sorun türünün toplam sayısı + ilk birkaç konumlu örneği.
struct Bucket {
    Bucket(const char* c, Severity s) : code(c), severity(s) {}

    const char* code;
    Severity severity;
    std::size_t count = 0;
    std::vector<Issue> issues;
};

std::string edgeText(const MeshTopology::Edge& e) {
    return "(" + std::to_string(e.a) + ", " + std::to_string(e.b) + ")";
}

} // namespace

Result<AnalysisResult> ValidationAnalysis::run(const AnalysisContext& ctx) const {
    const auto t0 = std::chrono::steady_clock::now();
    const TriangleMesh& mesh = ctx.mesh;
    const MeshTopology& topo = ctx.topology;
    const std::size_t nFaces = mesh.faces.size();
    const std::size_t nEdges = topo.edgeCount();

    if (nFaces == 0) return fail(ErrorCode::EmptyMesh, "Mesh has no faces");
    if (topo.faces.size() != nFaces || topo.weldedIndex.size() != mesh.vertices.size()) {
        return fail(ErrorCode::Internal, "Topology does not belong to this mesh");
    }

    // Üç geçiş: yüzler (çökmüş üçgen), kenarlar (sınıflandırma), yüzler (bileşenler).
    const double total = static_cast<double>(2 * nFaces + nEdges);
    auto tick = [&](std::size_t base, std::size_t i) -> bool {
        if (i % kChunk != 0) return true;
        if (ctx.cancelled()) return false;
        ctx.reportProgress((static_cast<double>(base) + static_cast<double>(i)) / total);
        return true;
    };
    auto cancelled = [] { return fail(ErrorCode::Cancelled, "Validation cancelled"); };

    Bucket nonManifold("non_manifold_edge", Severity::Error);
    Bucket winding("inconsistent_winding", Severity::Error);
    Bucket boundary("boundary_edge", Severity::Warning);
    Bucket degenerate("degenerate_triangle", Severity::Warning);
    const std::size_t cap = options_.maxIssuesPerCode;

    // Mesaj yalnızca saklanacak sorunlar için üretilir (milyonlarca string kurmayalım).
    auto wants = [&](const Bucket& b) { return b.issues.size() < cap; };
    auto addEdgeIssue = [&](Bucket& b, const MeshTopology::Edge& e, std::string message) {
        ++b.count;
        if (b.issues.size() < cap) {
            b.issues.push_back({b.code, b.severity, std::move(message),
                                {IssueLocation::Kind::Edge, {e.a, e.b}}});
        }
    };

    // --- geçiş 1: çökmüş / sıfır alanlı üçgenler ---
    for (std::size_t f = 0; f < nFaces; ++f) {
        if (!tick(0, f)) return cancelled();
        const auto face = static_cast<std::uint32_t>(f);

        const bool collapsedByWelding = topo.isCollapsed(face);
        const bool bad = isDegenerateFace(mesh, topo, face, options_.degenerateRatio);
        if (!bad) continue;

        ++degenerate.count;
        if (wants(degenerate)) {
            degenerate.issues.push_back(
                {degenerate.code, degenerate.severity,
                 collapsedByWelding
                     ? "Face " + std::to_string(f) +
                           " collapsed: two or more of its vertices coincide after welding."
                     : "Face " + std::to_string(f) + " has (almost) zero area: its vertices are nearly collinear.",
                 {IssueLocation::Kind::Face, {face}}});
        }
    }

    // --- geçiş 2: kenar sınıflandırması ---
    for (std::size_t i = 0; i < nEdges; ++i) {
        if (!tick(nFaces, i)) return cancelled();
        const auto e = static_cast<std::uint32_t>(i);
        const MeshTopology::Edge& edge = topo.edges[i];

        switch (topo.edgeKind(e)) {
            case EdgeKind::Interior:
                break;
            case EdgeKind::Boundary:
                addEdgeIssue(boundary, edge,
                             wants(boundary) ? "Edge " + edgeText(edge) + " belongs to only one face (open boundary)."
                                             : std::string());
                break;
            case EdgeKind::NonManifold:
                addEdgeIssue(nonManifold, edge,
                             wants(nonManifold)
                                 ? "Edge " + edgeText(edge) + " is shared by " +
                                       std::to_string(topo.usesOf(e).size()) + " faces (expected 2)."
                                 : std::string());
                break;
            case EdgeKind::InconsistentWinding: {
                std::string msg;
                if (wants(winding)) {
                    const auto uses = topo.usesOf(e);
                    msg = "Faces " + std::to_string(uses[0].face) + " and " + std::to_string(uses[1].face) +
                          " traverse edge " + edgeText(edge) + " in the same direction; one of them is flipped.";
                }
                addEdgeIssue(winding, edge, std::move(msg));
                break;
            }
        }
    }

    // --- geçiş 3: bağlı bileşenler (ortak kenar üzerinden) ---
    const std::size_t components = connectedComponents(topo).count;
    std::size_t liveFaces = 0;
    std::vector<std::uint8_t> vertexUsed(topo.weldedVertexCount(), 0);
    for (std::size_t f = 0; f < nFaces; ++f) {
        if (!tick(nFaces + nEdges, f)) return cancelled();
        const auto face = static_cast<std::uint32_t>(f);
        if (topo.isCollapsed(face)) continue;
        ++liveFaces;
        for (std::uint32_t v : topo.faces[f]) vertexUsed[v] = 1;
    }
    const std::size_t liveVertices =
        static_cast<std::size_t>(std::count(vertexUsed.begin(), vertexUsed.end(), std::uint8_t{1}));
    ctx.reportProgress(1.0);

    // --- sonuç ---
    AnalysisResult result;
    result.analysisName = name();

    const bool watertight = nEdges > 0 && boundary.count == 0 && nonManifold.count == 0;
    auto metric = [&](const char* n, double v, const char* unit) {
        result.metrics.push_back({n, v, unit});
    };
    metric("duplicate_vertex_count",
           static_cast<double>(mesh.vertexCount() - topo.weldedVertexCount()), "count");
    metric("degenerate_triangle_count", static_cast<double>(degenerate.count), "count");
    metric("boundary_edge_count", static_cast<double>(boundary.count), "count");
    metric("non_manifold_edge_count", static_cast<double>(nonManifold.count), "count");
    metric("inconsistent_winding_edge_count", static_cast<double>(winding.count), "count");
    metric("component_count", static_cast<double>(components), "count");
    // V - E + F (çökmüş yüzler ve onların kullanmadığı vertex'ler hariç). Kapalı, tek parçalı,
    // manifold bir yüzeyde 2 - 2*genus: küre/küp 2, simit 0.
    metric("euler_characteristic",
           static_cast<double>(liveVertices) - static_cast<double>(nEdges) + static_cast<double>(liveFaces), "");
    metric("is_watertight", watertight ? 1.0 : 0.0, "");

    // Ağırlık sırası: Error, Warning, Info.
    bool truncated = false;
    std::string truncatedText;
    for (Bucket* b : {&nonManifold, &winding, &boundary, &degenerate}) {
        if (b->count > b->issues.size()) {
            truncated = true;
            if (!truncatedText.empty()) truncatedText += ", ";
            truncatedText += std::string(b->code) + ": showing " + std::to_string(b->issues.size()) +
                             " of " + std::to_string(b->count);
        }
        for (Issue& issue : b->issues) result.issues.push_back(std::move(issue));
    }
    if (components > 1) {
        result.issues.push_back({"multiple_components", Severity::Info,
                                 "Mesh consists of " + std::to_string(components) +
                                     " separate connected components (connected through shared edges).",
                                 {}});
    }
    if (truncated) {
        result.issues.push_back({"issue_list_truncated", Severity::Info,
                                 "Issue list limited to " + std::to_string(cap) +
                                     " per type; totals are in the metrics (" + truncatedText + ").",
                                 {}});
    }

    if (nonManifold.count > 0 || winding.count > 0) {
        result.status = AnalysisStatus::Failed;
    } else if (boundary.count > 0 || degenerate.count > 0) {
        result.status = AnalysisStatus::Warnings;
    } else {
        result.status = AnalysisStatus::Passed;
    }
    result.elapsedSeconds =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    return result;
}

} // namespace meshkit
