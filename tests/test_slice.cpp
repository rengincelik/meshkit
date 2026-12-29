#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>

#include "meshkit/analysis/slice.hpp"
#include "mesh_fixtures.hpp"

using namespace meshkit;
using namespace meshkit::testing;

namespace {

Result<std::vector<Outline>> sliceTris(const std::vector<Tri>& tris, Axis axis, double offset) {
    const TriangleMesh mesh = soup(tris);
    const auto topo = buildTopology(mesh);
    EXPECT_TRUE(topo.has_value());
    return sliceMesh(mesh, *topo, axis, offset);
}

// Shoelace formülü; yönden bağımsız alan.
double area(const Outline& o) {
    double sum = 0.0;
    for (std::size_t i = 0; i < o.size(); ++i) {
        const Point2& a = o[i];
        const Point2& b = o[(i + 1) % o.size()];
        sum += a.u * b.v - b.u * a.v;
    }
    return std::abs(sum) / 2.0;
}

} // namespace

TEST(Slice, CubeMiddleGivesUnitSquare) {
    for (Axis axis : {Axis::X, Axis::Y, Axis::Z}) {
        const auto outlines = sliceTris(cubeTris(), axis, 0.5);
        ASSERT_TRUE(outlines.has_value());
        ASSERT_EQ(outlines->size(), 1u);
        EXPECT_NEAR(area(outlines->front()), 1.0, 1e-12);
    }
}

TEST(Slice, TetrahedronSectionIsSmallerTriangle) {
    // z = 0.5 kesiti, kenarları 0.5 olan dik üçgendir.
    const auto outlines = sliceTris(tetraTris(), Axis::Z, 0.5);
    ASSERT_TRUE(outlines.has_value());
    ASSERT_EQ(outlines->size(), 1u);
    EXPECT_NEAR(area(outlines->front()), 0.125, 1e-12);
}

TEST(Slice, TwoBodiesGiveTwoOutlines) {
    auto tris = cubeTris();
    const auto second = translatedTris(cubeTris(), 3.0, 0.0, 0.0);
    tris.insert(tris.end(), second.begin(), second.end());
    const auto outlines = sliceTris(tris, Axis::Z, 0.5);
    ASSERT_TRUE(outlines.has_value());
    EXPECT_EQ(outlines->size(), 2u);
}

TEST(Slice, PlaneOutsideTheMeshGivesNothing) {
    const auto outlines = sliceTris(cubeTris(), Axis::Z, 2.0);
    ASSERT_TRUE(outlines.has_value());
    EXPECT_TRUE(outlines->empty());
}

// Belgelenen kural: düzlemdeki vertex üst tarafta sayılır.
TEST(Slice, PlaneOnAFaceFollowsTheAboveRule) {
    const auto bottom = sliceTris(cubeTris(), Axis::Z, 0.0);
    const auto top = sliceTris(cubeTris(), Axis::Z, 1.0);
    ASSERT_TRUE(bottom.has_value());
    ASSERT_TRUE(top.has_value());
    EXPECT_TRUE(bottom->empty());
    ASSERT_EQ(top->size(), 1u);
    EXPECT_NEAR(area(top->front()), 1.0, 1e-12);
}

TEST(Slice, OpenMeshCrossedAtTheHoleIsAnError) {
    auto tris = cubeTris();
    tris.pop_back();   // yan yüzden bir üçgen çıkar
    const auto outlines = sliceTris(tris, Axis::Z, 0.5);
    ASSERT_FALSE(outlines.has_value());
    EXPECT_EQ(outlines.error().code, ErrorCode::MalformedFile);
}

// trace sonucu değiştirmez; küpün dört yan yüzü ikişer üçgendir.
TEST(Slice, TraceRecordsCrossedTrianglesAndLoops) {
    const TriangleMesh mesh = soup(cubeTris());
    const auto topo = buildTopology(mesh);
    ASSERT_TRUE(topo.has_value());
    SliceTrace trace;
    const auto outlines = sliceMesh(mesh, *topo, Axis::Z, 0.25, &trace);
    ASSERT_TRUE(outlines.has_value());
    EXPECT_EQ(trace.segments.size(), 8u);
    EXPECT_EQ(trace.crossings.size(), 8u);
    ASSERT_EQ(trace.loops.size(), outlines->size());
    EXPECT_EQ(trace.loops.front().size(), 8u);
    for (const auto& c : trace.crossings) {
        EXPECT_DOUBLE_EQ(c.point.z, 0.25);
        EXPECT_NE(c.da >= 0.0, c.db >= 0.0);
    }
    const auto plain = sliceMesh(mesh, *topo, Axis::Z, 0.25);
    ASSERT_TRUE(plain.has_value());
    EXPECT_EQ(plain->front().size(), outlines->front().size());
}

TEST(Slice, TraceKeepsSegmentsWhenTheOutlineDoesNotClose) {
    auto tris = cubeTris();
    tris.pop_back();
    const TriangleMesh mesh = soup(tris);
    const auto topo = buildTopology(mesh);
    ASSERT_TRUE(topo.has_value());
    SliceTrace trace;
    trace.loops.push_back({0});   // eski içerik temizlenmeli
    const auto outlines = sliceMesh(mesh, *topo, Axis::Z, 0.5, &trace);
    ASSERT_FALSE(outlines.has_value());
    EXPECT_EQ(trace.segments.size(), 7u);
    EXPECT_TRUE(trace.loops.empty());
}
