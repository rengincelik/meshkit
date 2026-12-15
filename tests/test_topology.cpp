#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <set>
#include <stop_token>
#include <vector>

#include "meshkit/io/stl_importer.hpp"
#include "meshkit/mesh/topology.hpp"

using namespace meshkit;

namespace {

using P = std::array<double, 3>;
using Tri = std::array<P, 3>;

// STL gibi üçgen çorbası: her üçgen kendi 3 vertex'ini taşır.
TriangleMesh soup(const std::vector<Tri>& tris) {
    TriangleMesh m;
    for (const Tri& t : tris) {
        const auto base = static_cast<std::uint32_t>(m.vertices.size());
        for (const P& p : t) m.vertices.emplace_back(p[0], p[1], p[2]);
        m.faces.push_back({base, base + 1, base + 2});
    }
    return m;
}

// Dış normale bakan (CCW) birim küp, 12 üçgen
std::vector<Tri> cube() {
    const P v[8] = {{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0},
                    {0, 0, 1}, {1, 0, 1}, {1, 1, 1}, {0, 1, 1}};
    const int f[12][3] = {{0, 3, 2}, {0, 2, 1}, {4, 5, 6}, {4, 6, 7}, {0, 1, 5}, {0, 5, 4},
                          {3, 7, 6}, {3, 6, 2}, {0, 4, 7}, {0, 7, 3}, {1, 2, 6}, {1, 6, 5}};
    std::vector<Tri> out;
    for (const auto& face : f) out.push_back({v[face[0]], v[face[1]], v[face[2]]});
    return out;
}

TriangleMesh cubeMesh() { return soup(cube()); }

MeshTopology build(const TriangleMesh& m, double tol = 1e-6) {
    auto t = buildTopology(m, tol);
    EXPECT_TRUE(t.has_value()) << (t ? "" : t.error().message);
    return t ? *t : MeshTopology{};
}

std::size_t countEdgesWithUses(const MeshTopology& t, std::size_t n) {
    std::size_t c = 0;
    for (std::uint32_t e = 0; e < t.edgeCount(); ++e) c += (t.usesOf(e).size() == n);
    return c;
}

TriangleMesh transformed(const TriangleMesh& m, double scale, double offset) {
    TriangleMesh out = m;
    for (Vec3d& v : out.vertices) v = {v.x * scale + offset, v.y * scale + offset, v.z * scale + offset};
    return out;
}

} // namespace

// ----------------------------------------------------------- closed cube ---

TEST(Topology, CubeWeldsToEightVertices) {
    TriangleMesh m = cubeMesh();
    MeshTopology t = build(m);
    EXPECT_EQ(m.vertexCount(), 36u);
    EXPECT_EQ(t.weldedVertexCount(), 8u);
    EXPECT_EQ(t.weldedIndex.size(), 36u);
}

TEST(Topology, CubeEulerCharacteristic) {
    MeshTopology t = build(cubeMesh());
    EXPECT_EQ(t.edgeCount(), 18u);
    const long chi = static_cast<long>(t.weldedVertexCount()) - static_cast<long>(t.edgeCount()) +
                     static_cast<long>(t.faces.size());
    EXPECT_EQ(chi, 2);   // küre topolojisi
}

TEST(Topology, CubeEveryEdgeHasTwoOppositeUses) {
    MeshTopology t = build(cubeMesh());
    for (std::uint32_t e = 0; e < t.edgeCount(); ++e) {
        auto uses = t.usesOf(e);
        ASSERT_EQ(uses.size(), 2u) << "edge " << e;
        EXPECT_NE(uses[0].forward, uses[1].forward) << "edge " << e;   // tutarlı yönlendirme
        EXPECT_LT(t.edges[e].a, t.edges[e].b);
    }
}

TEST(Topology, FaceEdgesPointBackToTheirFace) {
    MeshTopology t = build(cubeMesh());
    for (std::uint32_t f = 0; f < t.faces.size(); ++f) {
        EXPECT_FALSE(t.isCollapsed(f));
        for (std::uint32_t k = 0; k < 3; ++k) {
            const std::uint32_t e = t.faceEdges[f][k];
            ASSERT_NE(e, MeshTopology::kInvalidEdge);
            const std::uint32_t u = t.faces[f][k], w = t.faces[f][(k + 1) % 3];
            EXPECT_EQ(t.edges[e].a, std::min(u, w));
            EXPECT_EQ(t.edges[e].b, std::max(u, w));
            auto uses = t.usesOf(e);
            EXPECT_TRUE(std::any_of(uses.begin(), uses.end(),
                                    [&](const MeshTopology::EdgeUse& x) { return x.face == f; }));
        }
    }
}

TEST(Topology, WeldingDoesNotMoveSourceVertices) {
    TriangleMesh m = cubeMesh();
    const std::vector<Vec3d> before = m.vertices;
    MeshTopology t = build(m);
    EXPECT_EQ(m.vertices, before);
    for (std::size_t i = 0; i < m.vertexCount(); ++i) {
        EXPECT_EQ(m.vertices[t.representative[t.weldedIndex[i]]], m.vertices[i]);
    }
}

TEST(Topology, WeldedIndicesFollowFirstAppearanceOrder) {
    MeshTopology t = build(cubeMesh());
    EXPECT_TRUE(std::is_sorted(t.representative.begin(), t.representative.end()));
    EXPECT_EQ(t.weldedIndex[0], 0u);
}

// -------------------------------------------------------------- tolerance ---

TEST(Topology, TinyJitterStillWelds) {
    TriangleMesh m = cubeMesh();
    for (std::size_t i = 0; i < m.vertices.size(); ++i) {
        m.vertices[i].x += 1e-9 * std::sin(static_cast<double>(i));
        m.vertices[i].z += 1e-9 * std::cos(static_cast<double>(i));
    }
    EXPECT_EQ(build(m).weldedVertexCount(), 8u);
}

TEST(Topology, LargeJitterDoesNotWeld) {
    TriangleMesh m = cubeMesh();
    for (std::size_t i = 0; i < m.vertices.size(); ++i) m.vertices[i].x += 1e-4 * static_cast<double>(i);
    EXPECT_EQ(build(m).weldedVertexCount(), 36u);
}

TEST(Topology, ToleranceIsScaleIndependent) {
    for (double scale : {1e-3, 1.0, 1e3, 1e6}) {
        TriangleMesh m = cubeMesh();
        for (std::size_t i = 0; i < m.vertices.size(); ++i) {
            m.vertices[i].y += 1e-9 * std::sin(static_cast<double>(i));   // göreli 1e-9
        }
        EXPECT_EQ(build(transformed(m, scale, 0.0)).weldedVertexCount(), 8u) << "scale " << scale;
    }
}

TEST(Topology, FarFromOriginStillWelds) {
    TriangleMesh m = transformed(cubeMesh(), 1.0, 1e6);
    EXPECT_EQ(build(m).weldedVertexCount(), 8u);
}

TEST(Topology, ZeroToleranceWeldsOnlyExactDuplicates) {
    TriangleMesh m = cubeMesh();
    EXPECT_EQ(build(m, 0.0).weldedVertexCount(), 8u);
    m.vertices[5].x += 1e-12;
    EXPECT_EQ(build(m, 0.0).weldedVertexCount(), 9u);
}

TEST(Topology, WeldsToNearestCandidate) {
    // x ekseninde 0, 1.0, 0.45, 0.55 (bbox köşegeni 1). tol = 0.6 * 1 = 0.6.
    // 1.0, 0'a 1.0 uzak -> yeni vertex. 0.45 ve 0.55 ise iki adaya da tolerans içinde:
    // 0.45 daha yakın olan 0'a, 0.55 daha yakın olan 1.0'a gitmeli (ilk bulunana değil).
    TriangleMesh m;
    m.vertices = {{0, 0, 0}, {1, 0, 0}, {0.45, 0, 0}, {0.55, 0, 0}};
    m.faces = {{0, 1, 2}, {1, 2, 3}};
    MeshTopology t = build(m, 0.6);
    EXPECT_EQ(t.weldedVertexCount(), 2u);
    EXPECT_EQ(t.weldedIndex[2], t.weldedIndex[0]);
    EXPECT_EQ(t.weldedIndex[3], t.weldedIndex[1]);
}

// ------------------------------------------------------- broken topology ---

TEST(Topology, OpenCubeHasFourBoundaryEdges) {
    std::vector<Tri> tris = cube();
    tris.erase(tris.begin() + 2, tris.begin() + 4);   // üst yüzün iki üçgeni
    MeshTopology t = build(soup(tris));
    EXPECT_EQ(t.weldedVertexCount(), 8u);
    EXPECT_EQ(t.edgeCount(), 17u);
    EXPECT_EQ(countEdgesWithUses(t, 1), 4u);
    EXPECT_EQ(countEdgesWithUses(t, 2), 13u);
}

TEST(Topology, FlippedFaceGivesThreeSameDirectionEdges) {
    std::vector<Tri> tris = cube();
    std::swap(tris[0][1], tris[0][2]);   // tek üçgenin yönünü ters çevir
    MeshTopology t = build(soup(tris));
    std::size_t sameDirection = 0;
    for (std::uint32_t e = 0; e < t.edgeCount(); ++e) {
        auto uses = t.usesOf(e);
        if (uses.size() == 2 && uses[0].forward == uses[1].forward) ++sameDirection;
    }
    EXPECT_EQ(sameDirection, 3u);
}

TEST(Topology, ThreeTrianglesOnOneEdgeIsNonManifold) {
    const std::vector<Tri> tris = {
        Tri{P{0, 0, 0}, P{1, 0, 0}, P{0, 1, 0}},
        Tri{P{0, 0, 0}, P{1, 0, 0}, P{0, -1, 0}},
        Tri{P{0, 0, 0}, P{1, 0, 0}, P{0, 0, 1}},
    };
    MeshTopology t = build(soup(tris));
    EXPECT_EQ(t.weldedVertexCount(), 5u);
    EXPECT_EQ(t.edgeCount(), 7u);
    EXPECT_EQ(countEdgesWithUses(t, 3), 1u);
    EXPECT_EQ(countEdgesWithUses(t, 1), 6u);
}

TEST(Topology, CollapsedFaceIsExcludedFromEdgeTable) {
    const std::vector<Tri> tris = {
        Tri{P{0, 0, 0}, P{1, 0, 0}, P{0, 1, 0}},
        Tri{P{2, 0, 0}, P{2, 0, 0}, P{3, 1, 0}},   // iki köşe aynı nokta
    };
    MeshTopology t = build(soup(tris));
    EXPECT_FALSE(t.isCollapsed(0));
    ASSERT_TRUE(t.isCollapsed(1));
    EXPECT_EQ(t.faceEdges[1][1], MeshTopology::kInvalidEdge);
    EXPECT_EQ(t.edgeCount(), 3u);   // yalnızca ilk üçgenin kenarları
    EXPECT_EQ(countEdgesWithUses(t, 1), 3u);
}

TEST(Topology, SinglePointMeshDoesNotCrash) {
    TriangleMesh m;
    m.vertices = {{5, 5, 5}, {5, 5, 5}, {5, 5, 5}};
    m.faces = {{0, 1, 2}};
    MeshTopology t = build(m);
    EXPECT_EQ(t.weldedVertexCount(), 1u);
    EXPECT_TRUE(t.isCollapsed(0));
    EXPECT_EQ(t.edgeCount(), 0u);
    ASSERT_EQ(t.edgeUseOffsets.size(), 1u);
}

// ----------------------------------------------------------------- errors ---

TEST(Topology, EmptyMeshIsRejected) {
    auto t = buildTopology(TriangleMesh{});
    ASSERT_FALSE(t.has_value());
    EXPECT_EQ(t.error().code, ErrorCode::EmptyMesh);
}

TEST(Topology, OutOfRangeIndexIsRejected) {
    TriangleMesh m = cubeMesh();
    m.faces[3][1] = 9999;
    auto t = buildTopology(m);
    ASSERT_FALSE(t.has_value());
    EXPECT_EQ(t.error().code, ErrorCode::MalformedFile);
}

TEST(Topology, NonFiniteCoordinateIsRejected) {
    TriangleMesh m = cubeMesh();
    m.vertices[7].y = std::nan("");
    auto t = buildTopology(m);
    ASSERT_FALSE(t.has_value());
    EXPECT_EQ(t.error().code, ErrorCode::MalformedFile);
}

TEST(Topology, InvalidToleranceIsRejected) {
    for (double bad : {-1.0, std::nan(""), std::numeric_limits<double>::infinity()}) {
        auto t = buildTopology(cubeMesh(), bad);
        ASSERT_FALSE(t.has_value());
        EXPECT_EQ(t.error().code, ErrorCode::Internal);
    }
}

TEST(Topology, CancellationIsHonoured) {
    std::stop_source src;
    src.request_stop();
    auto t = buildTopology(cubeMesh(), 1e-6, src.get_token());
    ASSERT_FALSE(t.has_value());
    EXPECT_EQ(t.error().code, ErrorCode::Cancelled);
}

// ------------------------------------------------------------ integration ---

TEST(Topology, ImportedBinaryCubeFile) {
    auto m = loadStl(std::string(MESHKIT_TEST_DATA_DIR) + "/cube_binary.stl");
    ASSERT_TRUE(m.has_value()) << m.error().message;
    MeshTopology t = build(*m);
    EXPECT_EQ(t.weldedVertexCount(), 8u);
    EXPECT_EQ(t.edgeCount(), 18u);
    EXPECT_EQ(countEdgesWithUses(t, 2), 18u);
}

// ------------------------------------------------------------- edge kinds ---

namespace {

// [Interior, Boundary, NonManifold, InconsistentWinding] sırasıyla kenar sayıları
std::array<std::size_t, 4> kindCounts(const MeshTopology& t) {
    std::array<std::size_t, 4> counts{};
    for (std::uint32_t e = 0; e < t.edgeCount(); ++e) ++counts[static_cast<std::size_t>(t.edgeKind(e))];
    return counts;
}

} // namespace

TEST(EdgeKind, ClosedCubeIsAllInterior) {
    const auto c = kindCounts(build(cubeMesh()));
    EXPECT_EQ(c, (std::array<std::size_t, 4>{18, 0, 0, 0}));
}

TEST(EdgeKind, OpenCubeHasFourBoundaryEdges) {
    std::vector<Tri> tris = cube();
    tris.erase(tris.begin() + 2, tris.begin() + 4);
    const auto c = kindCounts(build(soup(tris)));
    EXPECT_EQ(c, (std::array<std::size_t, 4>{13, 4, 0, 0}));
}

TEST(EdgeKind, FlippedFaceGivesThreeInconsistentEdges) {
    std::vector<Tri> tris = cube();
    std::swap(tris[0][1], tris[0][2]);
    const auto c = kindCounts(build(soup(tris)));
    EXPECT_EQ(c, (std::array<std::size_t, 4>{15, 0, 0, 3}));
}

TEST(EdgeKind, ThreeTrianglesOnOneEdgeIsNonManifold) {
    const std::vector<Tri> tris = {
        Tri{P{0, 0, 0}, P{1, 0, 0}, P{0, 1, 0}},
        Tri{P{0, 0, 0}, P{1, 0, 0}, P{0, -1, 0}},
        Tri{P{0, 0, 0}, P{1, 0, 0}, P{0, 0, 1}},
    };
    const auto c = kindCounts(build(soup(tris)));
    EXPECT_EQ(c, (std::array<std::size_t, 4>{0, 6, 1, 0}));
}
