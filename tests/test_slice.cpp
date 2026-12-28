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
