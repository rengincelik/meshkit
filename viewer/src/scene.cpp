#include "meshkit/viewer/scene.hpp"

#include <algorithm>
#include <limits>

#include "meshkit/analysis/statistics.hpp"
#include "meshkit/analysis/validation.hpp"
#include "meshkit/io/importer.hpp"
#include "meshkit/mesh/topology.hpp"
#include "meshkit/report/json_writer.hpp"
#include "meshkit/version.hpp"

namespace meshkit::viewer {

Result<Scene> buildScene(std::string_view bytes, const std::string& fileName, Model* keep) {
    const IMeshImporter* importer = findImporter(fileName);
    if (!importer) {
        return fail(ErrorCode::UnsupportedFormat,
                    "Unsupported file type: " + fileName + " (supported: .stl, .obj)");
    }
    auto mesh = importer->parse(bytes);
    if (!mesh) return tl::unexpected(mesh.error());
    // İndeks ve sonlu koordinat doğrulaması da burada yapılır; aşağısı buna güvenir.
    auto topology = buildTopology(*mesh);
    if (!topology) return tl::unexpected(topology.error());

    Report report;
    report.generator = std::string("meshkit viewer ") + version();
    report.subject = fileName;
    report.unitNote = "unknown (source units not specified)";
    const AnalysisContext ctx{*mesh, *topology};
    const StatisticsAnalysis statistics;
    const ValidationAnalysis validation;
    for (const IAnalysis* analysis : {static_cast<const IAnalysis*>(&statistics),
                                      static_cast<const IAnalysis*>(&validation)}) {
        auto result = analysis->run(ctx);
        if (!result) return tl::unexpected(result.error());
        report.results.push_back(std::move(*result));
    }

    Scene scene;
    scene.reportJson = toJson(report);

    constexpr double inf = std::numeric_limits<double>::infinity();
    Vec3d lo{inf, inf, inf}, hi{-inf, -inf, -inf};
    for (const auto& face : mesh->faces) {
        for (std::uint32_t i : face) {
            const Vec3d& p = mesh->vertices[i];
            lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
            hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
        }
    }
    const Vec3d center = (lo + hi) * 0.5;
    scene.origin = {center.x, center.y, center.z};
    scene.halfSize = {(hi.x - lo.x) * 0.5, (hi.y - lo.y) * 0.5, (hi.z - lo.z) * 0.5};

    scene.positions.reserve(mesh->vertices.size() * 3);
    for (const Vec3d& p : mesh->vertices) {
        const Vec3d r = p - center;
        scene.positions.insert(scene.positions.end(), {static_cast<float>(r.x),
                                                       static_cast<float>(r.y),
                                                       static_cast<float>(r.z)});
    }

    scene.triangles.reserve(mesh->faces.size() * 3);
    for (const auto& face : mesh->faces) {
        scene.triangles.insert(scene.triangles.end(), face.begin(), face.end());
    }

    scene.edges.reserve(topology->edgeCount() * 2);
    for (const auto& edge : topology->edges) {
        scene.edges.push_back(topology->representative[edge.a]);
        scene.edges.push_back(topology->representative[edge.b]);
    }

    // Hiçbir yüzün kullanmadığı vertex (OBJ'de olabilir) nokta olarak gösterilmez.
    std::vector<bool> used(topology->weldedVertexCount(), false);
    for (const auto& face : topology->faces) {
        for (std::uint32_t w : face) used[w] = true;
    }
    for (std::size_t w = 0; w < used.size(); ++w) {
        if (used[w]) scene.points.push_back(topology->representative[w]);
    }
    if (keep) *keep = Model{std::move(*mesh), std::move(*topology), scene.origin};
    return scene;
}

} // namespace meshkit::viewer
