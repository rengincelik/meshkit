#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <optional>
#include <stop_token>
#include <string>
#include <vector>

#include "meshkit/analysis/statistics.hpp"
#include "meshkit/io/stl_importer.hpp"
#include "mesh_fixtures.hpp"

using namespace meshkit;
using namespace meshkit::testing;

namespace {

AnalysisResult analyze(const TriangleMesh& mesh, std::stop_token stop = {},
                       ProgressCallback progress = {}) {
    auto topo = buildTopology(mesh);
    EXPECT_TRUE(topo.has_value());
    if (!topo) return {};
    AnalysisContext ctx{mesh, *topo, stop, std::move(progress)};
    auto r = StatisticsAnalysis{}.run(ctx);
    EXPECT_TRUE(r.has_value()) << (r ? "" : r.error().message);
    return r ? *r : AnalysisResult{};
}

std::optional<double> metric(const AnalysisResult& r, const std::string& name) {
    for (const Metric& m : r.metrics)
        if (m.name == name) return m.value;
    return std::nullopt;
}

bool hasIssue(const AnalysisResult& r, const std::string& code) {
    return std::any_of(r.issues.begin(), r.issues.end(),
                       [&](const Issue& i) { return i.code == code; });
}

double need(const AnalysisResult& r, const std::string& name) {
    auto v = metric(r, name);
    EXPECT_TRUE(v.has_value()) << "missing metric " << name;
    return v.value_or(std::nan(""));
}

} // namespace

TEST(Statistics, UnitCube) {
    AnalysisResult r = analyze(soup(cubeTris()));
    EXPECT_EQ(r.analysisName, "statistics");
    EXPECT_EQ(r.status, AnalysisStatus::Passed);
    EXPECT_TRUE(r.issues.empty());

    EXPECT_EQ(need(r, "face_count"), 12.0);
    EXPECT_EQ(need(r, "vertex_count"), 36.0);
    EXPECT_EQ(need(r, "welded_vertex_count"), 8.0);
    EXPECT_EQ(need(r, "edge_count"), 18.0);

    EXPECT_NEAR(need(r, "surface_area"), 6.0, 1e-12);
    EXPECT_NEAR(need(r, "signed_volume"), 1.0, 1e-12);

    EXPECT_DOUBLE_EQ(need(r, "bbox_min_x"), 0.0);
    EXPECT_DOUBLE_EQ(need(r, "bbox_max_z"), 1.0);
    EXPECT_DOUBLE_EQ(need(r, "bbox_size_y"), 1.0);
    EXPECT_NEAR(need(r, "bbox_diagonal"), std::sqrt(3.0), 1e-15);
}

TEST(Statistics, MetricUnits) {
    AnalysisResult r = analyze(soup(cubeTris()));
    for (const Metric& m : r.metrics) {
        if (m.name == "surface_area") EXPECT_EQ(m.unit, "model_units^2");
        if (m.name == "signed_volume") EXPECT_EQ(m.unit, "model_units^3");
        if (m.name == "face_count") EXPECT_EQ(m.unit, "count");
        if (m.name == "bbox_diagonal") EXPECT_EQ(m.unit, "model_units");
    }
    EXPECT_GE(r.elapsedSeconds, 0.0);
}

TEST(Statistics, TetrahedronAsymmetricCheck) {
    AnalysisResult r = analyze(soup(tetraTris()));
    EXPECT_EQ(r.status, AnalysisStatus::Passed);
    EXPECT_NEAR(need(r, "signed_volume"), 1.0 / 6.0, 1e-15);
    EXPECT_NEAR(need(r, "surface_area"), 1.5 + std::sqrt(3.0) / 2.0, 1e-14);
}

TEST(Statistics, ScaleBehavesAsExpected) {
    for (double s : {1e-3, 1e3}) {
        AnalysisResult r = analyze(soup(transformedTris(cubeTris(), s, 0.0)));
        EXPECT_NEAR(need(r, "surface_area") / (6.0 * s * s), 1.0, 1e-12) << "scale " << s;
        EXPECT_NEAR(need(r, "signed_volume") / (s * s * s), 1.0, 1e-12) << "scale " << s;
    }
}

TEST(Statistics, VolumeSurvivesLargeCoordinateOffset) {
    // Orijine göre hesaplansaydı 1e18 mertebesinde terimler birbirini götürür ve yuvarlama
    // hatası ~1e2 olurdu. Ofset bilerek tam sayı değil: tam sayı koordinatlarda çarpımlar
    // neredeyse tam hesaplandığı için orijin referansı da bu testi geçiyordu.
    AnalysisResult r = analyze(soup(transformedTris(cubeTris(), 1.0, 1e6 + 0.123456789)));
    EXPECT_NEAR(need(r, "signed_volume"), 1.0, 1e-6);
    EXPECT_NEAR(need(r, "surface_area"), 6.0, 1e-6);
}

TEST(Statistics, InwardFacingCubeHasNegativeVolume) {
    AnalysisResult r = analyze(soup(flippedTris(cubeTris())));
    EXPECT_EQ(r.status, AnalysisStatus::Warnings);
    EXPECT_NEAR(need(r, "signed_volume"), -1.0, 1e-12);
    EXPECT_TRUE(hasIssue(r, "negative_volume"));
    EXPECT_FALSE(hasIssue(r, "volume_unreliable"));
}

TEST(Statistics, OpenMeshOmitsVolume) {
    std::vector<Tri> tris = cubeTris();
    tris.erase(tris.begin() + 2, tris.begin() + 4);   // üst yüz yok
    AnalysisResult r = analyze(soup(tris));
    EXPECT_EQ(r.status, AnalysisStatus::Warnings);
    EXPECT_FALSE(metric(r, "signed_volume").has_value());
    EXPECT_TRUE(hasIssue(r, "volume_unreliable"));
    EXPECT_NEAR(need(r, "surface_area"), 5.0, 1e-12);   // alan yine güvenilir
    EXPECT_EQ(need(r, "face_count"), 10.0);
}

TEST(Statistics, UnreliableMessageNamesTheCause) {
    std::vector<Tri> tris = cubeTris();
    tris.erase(tris.begin() + 2, tris.begin() + 4);
    AnalysisResult r = analyze(soup(tris));
    ASSERT_EQ(r.issues.size(), 1u);
    EXPECT_NE(r.issues[0].message.find("4 boundary edge"), std::string::npos) << r.issues[0].message;
}

TEST(Statistics, InconsistentWindingOmitsVolume) {
    std::vector<Tri> tris = cubeTris();
    std::swap(tris[0][1], tris[0][2]);   // tek yüz ters
    AnalysisResult r = analyze(soup(tris));
    EXPECT_FALSE(metric(r, "signed_volume").has_value());
    EXPECT_TRUE(hasIssue(r, "volume_unreliable"));
    ASSERT_FALSE(r.issues.empty());
    EXPECT_NE(r.issues[0].message.find("inconsistent winding"), std::string::npos);
    EXPECT_NEAR(need(r, "surface_area"), 6.0, 1e-12);
}

TEST(Statistics, NonManifoldEdgeOmitsVolume) {
    const std::vector<Tri> tris = {
        Tri{P{0, 0, 0}, P{1, 0, 0}, P{0, 1, 0}},
        Tri{P{0, 0, 0}, P{1, 0, 0}, P{0, -1, 0}},
        Tri{P{0, 0, 0}, P{1, 0, 0}, P{0, 0, 1}},
    };
    AnalysisResult r = analyze(soup(tris));
    EXPECT_FALSE(metric(r, "signed_volume").has_value());
    EXPECT_TRUE(hasIssue(r, "volume_unreliable"));
    ASSERT_FALSE(r.issues.empty());
    EXPECT_NE(r.issues[0].message.find("non-manifold"), std::string::npos);
}

TEST(Statistics, BboxIgnoresUnreferencedVertices) {
    TriangleMesh m = soup(cubeTris());
    m.vertices.emplace_back(100.0, 100.0, 100.0);   // hiçbir yüz kullanmıyor
    AnalysisResult r = analyze(m);
    EXPECT_DOUBLE_EQ(need(r, "bbox_max_x"), 1.0);
}

TEST(Statistics, CancellationIsHonoured) {
    TriangleMesh m = soup(cubeTris());
    auto topo = buildTopology(m);
    ASSERT_TRUE(topo.has_value());
    std::stop_source src;
    src.request_stop();
    AnalysisContext ctx{m, *topo, src.get_token(), {}};
    auto r = StatisticsAnalysis{}.run(ctx);
    ASSERT_FALSE(r.has_value());
    EXPECT_EQ(r.error().code, ErrorCode::Cancelled);
}

TEST(Statistics, ProgressIsMonotonicAndEndsAtOne) {
    // 2 * 200 * 200 = 80000 yüz: kontrol aralığını (65536) aşar
    const int n = 200;
    std::vector<Tri> tris;
    for (int i = 0; i < n; ++i) {
        for (int j = 0; j < n; ++j) {
            const double x = i, y = j;
            tris.push_back(Tri{P{x, y, 0}, P{x + 1, y, 0}, P{x + 1, y + 1, 0}});
            tris.push_back(Tri{P{x, y, 0}, P{x + 1, y + 1, 0}, P{x, y + 1, 0}});
        }
    }
    std::vector<double> seen;
    AnalysisResult r = analyze(soup(tris), {}, [&](double f) { seen.push_back(f); });
    ASSERT_GE(seen.size(), 3u);
    EXPECT_TRUE(std::is_sorted(seen.begin(), seen.end()));
    EXPECT_DOUBLE_EQ(seen.back(), 1.0);
    EXPECT_GE(seen.front(), 0.0);
    // düz plaka: alan n*n, kapalı değil -> hacim yok
    EXPECT_NEAR(need(r, "surface_area"), n * n, 1e-9);
    EXPECT_FALSE(metric(r, "signed_volume").has_value());
}

TEST(Statistics, MismatchedTopologyIsRejected) {
    TriangleMesh a = soup(cubeTris());
    TriangleMesh b = soup(tetraTris());
    auto topoOfB = buildTopology(b);
    ASSERT_TRUE(topoOfB.has_value());
    AnalysisContext ctx{a, *topoOfB, {}, {}};
    auto r = StatisticsAnalysis{}.run(ctx);
    ASSERT_FALSE(r.has_value());
    EXPECT_EQ(r.error().code, ErrorCode::Internal);
}

TEST(Statistics, ImportedBinaryCubeFile) {
    auto m = loadStl(std::string(MESHKIT_TEST_DATA_DIR) + "/cube_binary.stl");
    ASSERT_TRUE(m.has_value()) << m.error().message;
    AnalysisResult r = analyze(*m);
    EXPECT_EQ(r.status, AnalysisStatus::Passed);
    EXPECT_NEAR(need(r, "signed_volume"), 1.0, 1e-12);
    EXPECT_NEAR(need(r, "surface_area"), 6.0, 1e-12);
}

TEST(Statistics, TorusVolumeIsCloseToAnalyticValue) {
    // Simit: kapalı, manifold, dışa yönlü. Çokgen yaklaşımı gerçek hacmin biraz altında kalır.
    const double pi = std::acos(-1.0);
    AnalysisResult r = analyze(soup(torusTris(48, 32, 3.0, 1.0)));
    EXPECT_EQ(r.status, AnalysisStatus::Passed);
    const double ratio = need(r, "signed_volume") / (2.0 * pi * pi * 3.0 * 1.0 * 1.0);
    EXPECT_GT(ratio, 0.97);
    EXPECT_LT(ratio, 1.0);
}
