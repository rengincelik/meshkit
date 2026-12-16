#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <optional>
#include <stop_token>
#include <string>
#include <vector>

#include "meshkit/analysis/statistics.hpp"
#include "meshkit/analysis/validation.hpp"
#include "meshkit/io/stl_importer.hpp"
#include "mesh_fixtures.hpp"

using namespace meshkit;
using namespace meshkit::testing;

namespace {

AnalysisResult validate(const TriangleMesh& mesh, ValidationOptions options = {},
                        std::stop_token stop = {}, ProgressCallback progress = {}) {
    auto topo = buildTopology(mesh);
    EXPECT_TRUE(topo.has_value());
    if (!topo) return {};
    AnalysisContext ctx{mesh, *topo, stop, std::move(progress)};
    auto r = ValidationAnalysis{options}.run(ctx);
    EXPECT_TRUE(r.has_value()) << (r ? "" : r.error().message);
    return r ? *r : AnalysisResult{};
}

double metric(const AnalysisResult& r, const std::string& name) {
    for (const Metric& m : r.metrics)
        if (m.name == name) return m.value;
    ADD_FAILURE() << "missing metric " << name;
    return std::nan("");
}

std::size_t issuesWithCode(const AnalysisResult& r, const std::string& code) {
    return static_cast<std::size_t>(std::count_if(r.issues.begin(), r.issues.end(),
                                                  [&](const Issue& i) { return i.code == code; }));
}

const Issue* firstIssue(const AnalysisResult& r, const std::string& code) {
    for (const Issue& i : r.issues)
        if (i.code == code) return &i;
    return nullptr;
}

TriangleMesh fromFile(const char* name) {
    auto m = loadStl(std::string(MESHKIT_TEST_DATA_DIR) + "/" + name);
    EXPECT_TRUE(m.has_value()) << (m ? "" : m.error().message);
    return m ? *m : TriangleMesh{};
}

// Hiç sorunu olmayan mesh için ortak beklenti
void expectClean(const AnalysisResult& r) {
    EXPECT_EQ(r.status, AnalysisStatus::Passed);
    EXPECT_TRUE(r.issues.empty());
    EXPECT_EQ(metric(r, "boundary_edge_count"), 0.0);
    EXPECT_EQ(metric(r, "non_manifold_edge_count"), 0.0);
    EXPECT_EQ(metric(r, "inconsistent_winding_edge_count"), 0.0);
    EXPECT_EQ(metric(r, "degenerate_triangle_count"), 0.0);
    EXPECT_EQ(metric(r, "is_watertight"), 1.0);
}

} // namespace

// ------------------------------------------------------------ healthy meshes ---

TEST(Validation, CleanCube) {
    AnalysisResult r = validate(soup(cubeTris()));
    EXPECT_EQ(r.analysisName, "validation");
    expectClean(r);
    EXPECT_EQ(metric(r, "component_count"), 1.0);
    EXPECT_EQ(metric(r, "euler_characteristic"), 2.0);
    EXPECT_EQ(metric(r, "duplicate_vertex_count"), 28.0);   // 36 ham - 8 birleşik: STL'de beklenen
    EXPECT_GE(r.elapsedSeconds, 0.0);
}

TEST(Validation, CleanTetrahedron) {
    AnalysisResult r = validate(soup(tetraTris()));
    expectClean(r);
    EXPECT_EQ(metric(r, "euler_characteristic"), 2.0);
}

TEST(Validation, TorusHasEulerCharacteristicZero) {
    // Simit: kapalı, manifold, tutarlı yönlü ama küre değil. Delikli yüzeyde V-E+F = 0.
    AnalysisResult r = validate(soup(torusTris(12, 8, 3.0, 1.0)));
    expectClean(r);
    EXPECT_EQ(metric(r, "euler_characteristic"), 0.0);
    EXPECT_EQ(metric(r, "component_count"), 1.0);
}

// ------------------------------------------------------------- broken meshes ---

TEST(Validation, OpenCubeReportsFourLocatedBoundaryEdges) {
    std::vector<Tri> tris = cubeTris();
    tris.erase(tris.begin() + 2, tris.begin() + 4);   // üst yüz yok
    AnalysisResult r = validate(soup(tris));

    EXPECT_EQ(r.status, AnalysisStatus::Warnings);
    EXPECT_EQ(metric(r, "boundary_edge_count"), 4.0);
    EXPECT_EQ(metric(r, "is_watertight"), 0.0);
    EXPECT_EQ(metric(r, "non_manifold_edge_count"), 0.0);
    EXPECT_EQ(issuesWithCode(r, "boundary_edge"), 4u);
    for (const Issue& i : r.issues) {
        EXPECT_EQ(i.severity, Severity::Warning);
        ASSERT_EQ(i.location.kind, IssueLocation::Kind::Edge);
        ASSERT_EQ(i.location.indices.size(), 2u);
        EXPECT_LT(i.location.indices[0], i.location.indices[1]);
        EXPECT_LT(i.location.indices[1], 8u);   // birleşik indeks: 8 köşe
    }
}

TEST(Validation, FlippedFaceReportsThreeInconsistentEdges) {
    std::vector<Tri> tris = cubeTris();
    std::swap(tris[0][1], tris[0][2]);
    AnalysisResult r = validate(soup(tris));

    EXPECT_EQ(r.status, AnalysisStatus::Failed);
    EXPECT_EQ(metric(r, "inconsistent_winding_edge_count"), 3.0);
    EXPECT_EQ(issuesWithCode(r, "inconsistent_winding"), 3u);
    EXPECT_EQ(metric(r, "boundary_edge_count"), 0.0);
    EXPECT_EQ(metric(r, "is_watertight"), 1.0);   // delik yok, sadece yön tutarsız
    const Issue* i = firstIssue(r, "inconsistent_winding");
    ASSERT_NE(i, nullptr);
    EXPECT_EQ(i->severity, Severity::Error);
    EXPECT_NE(i->message.find("flipped"), std::string::npos) << i->message;
}

TEST(Validation, ThreeTrianglesOnOneEdgeIsNonManifold) {
    const std::vector<Tri> tris = {
        Tri{P{0, 0, 0}, P{1, 0, 0}, P{0, 1, 0}},
        Tri{P{0, 0, 0}, P{1, 0, 0}, P{0, -1, 0}},
        Tri{P{0, 0, 0}, P{1, 0, 0}, P{0, 0, 1}},
    };
    AnalysisResult r = validate(soup(tris));

    EXPECT_EQ(r.status, AnalysisStatus::Failed);
    EXPECT_EQ(metric(r, "non_manifold_edge_count"), 1.0);
    EXPECT_EQ(metric(r, "boundary_edge_count"), 6.0);
    EXPECT_EQ(metric(r, "is_watertight"), 0.0);
    ASSERT_FALSE(r.issues.empty());
    EXPECT_EQ(r.issues.front().code, "non_manifold_edge");   // Error, Warning'den önce gelir
    EXPECT_NE(r.issues.front().message.find("3 faces"), std::string::npos) << r.issues.front().message;
}

TEST(Validation, IssuesAreOrderedBySeverity) {
    const std::vector<Tri> tris = {
        Tri{P{0, 0, 0}, P{1, 0, 0}, P{0, 1, 0}},
        Tri{P{0, 0, 0}, P{1, 0, 0}, P{0, -1, 0}},
        Tri{P{0, 0, 0}, P{1, 0, 0}, P{0, 0, 1}},
    };
    AnalysisResult r = validate(soup(tris));
    ASSERT_GE(r.issues.size(), 2u);
    for (std::size_t k = 1; k < r.issues.size(); ++k) {
        EXPECT_GE(static_cast<int>(r.issues[k - 1].severity), static_cast<int>(r.issues[k].severity));
    }
}

// ------------------------------------------------------ degenerate triangles ---

TEST(Validation, CollinearTriangleIsDegenerate) {
    std::vector<Tri> tris = cubeTris();
    tris.push_back(Tri{P{2, 0, 0}, P{3, 0, 0}, P{4, 0, 0}});
    AnalysisResult r = validate(soup(tris));

    EXPECT_EQ(metric(r, "degenerate_triangle_count"), 1.0);
    const Issue* i = firstIssue(r, "degenerate_triangle");
    ASSERT_NE(i, nullptr);
    ASSERT_EQ(i->location.kind, IssueLocation::Kind::Face);
    ASSERT_EQ(i->location.indices.size(), 1u);
    EXPECT_EQ(i->location.indices[0], 12u);   // küpten sonra eklenen 13. yüz
}

TEST(Validation, TriangleCollapsedByWeldingIsDegenerate) {
    std::vector<Tri> tris = cubeTris();
    tris.push_back(Tri{P{2, 0, 0}, P{2, 0, 0}, P{3, 1, 0}});   // iki köşe aynı nokta
    AnalysisResult r = validate(soup(tris));

    EXPECT_EQ(metric(r, "degenerate_triangle_count"), 1.0);
    const Issue* i = firstIssue(r, "degenerate_triangle");
    ASSERT_NE(i, nullptr);
    EXPECT_NE(i->message.find("collapsed"), std::string::npos) << i->message;
    EXPECT_EQ(metric(r, "component_count"), 1.0);   // çökmüş yüz bileşen sayılmaz
}

TEST(Validation, ThinButHealthyTriangleIsNotDegenerate) {
    // Yükseklik 1e-3, taban 1: |cross| / L^2 = 1e-3 >> 1e-6
    const std::vector<Tri> tris = {Tri{P{0, 0, 0}, P{1, 0, 0}, P{0.5, 1e-3, 0}}};
    EXPECT_EQ(metric(validate(soup(tris)), "degenerate_triangle_count"), 0.0);
}

TEST(Validation, ExtremeSliverIsDegenerate) {
    const std::vector<Tri> tris = {Tri{P{0, 0, 0}, P{1, 0, 0}, P{0.5, 1e-9, 0}}};
    EXPECT_EQ(metric(validate(soup(tris)), "degenerate_triangle_count"), 1.0);
}

TEST(Validation, DegenerateDetectionIsScaleIndependent) {
    for (double scale : {1e-3, 1.0, 1e6}) {
        std::vector<Tri> tris = cubeTris();
        tris.push_back(Tri{P{2, 0, 0}, P{3, 0, 0}, P{4, 0, 0}});
        std::vector<Tri> flipped = tris;
        std::swap(flipped[0][1], flipped[0][2]);

        AnalysisResult a = validate(soup(transformedTris(tris, scale, 0.0)));
        AnalysisResult b = validate(soup(transformedTris(flipped, scale, 0.0)));
        EXPECT_EQ(metric(a, "degenerate_triangle_count"), 1.0) << "scale " << scale;
        EXPECT_EQ(metric(b, "inconsistent_winding_edge_count"), 3.0) << "scale " << scale;
    }
}

// -------------------------------------------------------- connected components ---

TEST(Validation, TwoSeparateCubesAreTwoComponents) {
    std::vector<Tri> tris = cubeTris();
    for (const Tri& t : translatedTris(cubeTris(), 5, 0, 0)) tris.push_back(t);
    AnalysisResult r = validate(soup(tris));

    EXPECT_EQ(metric(r, "component_count"), 2.0);
    EXPECT_EQ(metric(r, "euler_characteristic"), 4.0);   // 2 küre: 2 + 2
    EXPECT_EQ(issuesWithCode(r, "multiple_components"), 1u);
    EXPECT_EQ(r.status, AnalysisStatus::Passed);          // Info durumu bozmaz
}

TEST(Validation, CubesTouchingOnlyAtACornerStayTwoComponents) {
    // Ortak yalnızca (1,1,1) köşesi: kenar paylaşılmadığı için ayrı parça sayılır.
    std::vector<Tri> tris = cubeTris();
    for (const Tri& t : translatedTris(cubeTris(), 1, 1, 1)) tris.push_back(t);
    AnalysisResult r = validate(soup(tris));
    EXPECT_EQ(metric(r, "component_count"), 2.0);
    EXPECT_EQ(metric(r, "non_manifold_edge_count"), 0.0);
}

// ------------------------------------------------------------ issue list limit ---

TEST(Validation, IssueListIsCappedButTotalsStayExact) {
    const TriangleMesh plate = soup(plateTris(20));   // 4 * 20 = 80 boundary kenar

    ValidationOptions few;
    few.maxIssuesPerCode = 10;
    AnalysisResult r = validate(plate, few);
    EXPECT_EQ(metric(r, "boundary_edge_count"), 80.0);
    EXPECT_EQ(issuesWithCode(r, "boundary_edge"), 10u);
    EXPECT_EQ(issuesWithCode(r, "issue_list_truncated"), 1u);

    ValidationOptions none;
    none.maxIssuesPerCode = 0;
    r = validate(plate, none);
    EXPECT_EQ(metric(r, "boundary_edge_count"), 80.0);
    EXPECT_EQ(issuesWithCode(r, "boundary_edge"), 0u);
    EXPECT_EQ(r.status, AnalysisStatus::Warnings);   // durum saklanan değil, gerçek sayıdan gelir

    ValidationOptions many;
    many.maxIssuesPerCode = 1000;
    r = validate(plate, many);
    EXPECT_EQ(issuesWithCode(r, "boundary_edge"), 80u);
    EXPECT_EQ(issuesWithCode(r, "issue_list_truncated"), 0u);
}

// ------------------------------------------------------ cancellation, progress ---

TEST(Validation, CancellationIsHonoured) {
    TriangleMesh m = soup(cubeTris());
    auto topo = buildTopology(m);
    ASSERT_TRUE(topo.has_value());
    std::stop_source src;
    src.request_stop();
    AnalysisContext ctx{m, *topo, src.get_token(), {}};
    auto r = ValidationAnalysis{}.run(ctx);
    ASSERT_FALSE(r.has_value());
    EXPECT_EQ(r.error().code, ErrorCode::Cancelled);
}

TEST(Validation, ProgressIsMonotonicAndEndsAtOne) {
    std::vector<double> seen;
    validate(soup(plateTris(200)), {}, {}, [&](double f) { seen.push_back(f); });   // 80000 yüz
    ASSERT_GE(seen.size(), 3u);
    EXPECT_TRUE(std::is_sorted(seen.begin(), seen.end()));
    EXPECT_DOUBLE_EQ(seen.back(), 1.0);
    EXPECT_GE(seen.front(), 0.0);
}

TEST(Validation, MismatchedTopologyIsRejected) {
    TriangleMesh a = soup(cubeTris());
    TriangleMesh b = soup(tetraTris());
    auto topoOfB = buildTopology(b);
    ASSERT_TRUE(topoOfB.has_value());
    AnalysisContext ctx{a, *topoOfB, {}, {}};
    auto r = ValidationAnalysis{}.run(ctx);
    ASSERT_FALSE(r.has_value());
    EXPECT_EQ(r.error().code, ErrorCode::Internal);
}

// ------------------------------------------------------ files + consistency ---

TEST(Validation, CubeFileIsClean) {
    expectClean(validate(fromFile("cube_binary.stl")));
}

TEST(Validation, OpenCubeFile) {
    AnalysisResult r = validate(fromFile("open_cube.stl"));
    EXPECT_EQ(r.status, AnalysisStatus::Warnings);
    EXPECT_EQ(metric(r, "boundary_edge_count"), 4.0);
}

TEST(Validation, FlippedFaceFile) {
    AnalysisResult r = validate(fromFile("flipped_face.stl"));
    EXPECT_EQ(r.status, AnalysisStatus::Failed);
    EXPECT_EQ(metric(r, "inconsistent_winding_edge_count"), 3.0);
}

TEST(Validation, DegenerateFile) {
    AnalysisResult r = validate(fromFile("degenerate.stl"));
    EXPECT_EQ(metric(r, "degenerate_triangle_count"), 1.0);
    EXPECT_EQ(metric(r, "boundary_edge_count"), 3.0);   // kübe bağlı olmayan üçgenin 3 kenarı
    EXPECT_EQ(metric(r, "component_count"), 2.0);
}

TEST(Validation, NonManifoldFile) {
    AnalysisResult r = validate(fromFile("non_manifold.stl"));
    EXPECT_EQ(r.status, AnalysisStatus::Failed);
    EXPECT_EQ(metric(r, "non_manifold_edge_count"), 1.0);
    EXPECT_EQ(metric(r, "boundary_edge_count"), 6.0);
}

TEST(Validation, AgreesWithStatisticsAboutVolumeReliability) {
    // statistics "hacim güvenilir" diyorsa validation hiç kenar sorunu bulmamalı, ve tersi.
    const char* files[] = {"cube_binary.stl", "open_cube.stl", "flipped_face.stl",
                           "degenerate.stl", "non_manifold.stl"};
    for (const char* name : files) {
        TriangleMesh m = fromFile(name);
        auto topo = buildTopology(m);
        ASSERT_TRUE(topo.has_value()) << name;
        AnalysisContext ctx{m, *topo};
        auto stats = StatisticsAnalysis{}.run(ctx);
        auto valid = ValidationAnalysis{}.run(ctx);
        ASSERT_TRUE(stats.has_value() && valid.has_value()) << name;

        const bool volumeReported =
            std::any_of(stats->metrics.begin(), stats->metrics.end(),
                        [](const Metric& x) { return x.name == "signed_volume"; });
        const double edgeProblems = metric(*valid, "boundary_edge_count") +
                                    metric(*valid, "non_manifold_edge_count") +
                                    metric(*valid, "inconsistent_winding_edge_count");
        EXPECT_EQ(volumeReported, edgeProblems == 0.0) << name;
    }
}
