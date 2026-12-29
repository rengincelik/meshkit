#include <gtest/gtest.h>

#include "meshkit/viewer/slice.hpp"
#include "mesh_fixtures.hpp"

using namespace meshkit;
using namespace meshkit::viewer;

namespace {

Model modelOf(const std::vector<meshkit::testing::Tri>& tris) {
    Model model;
    model.mesh = meshkit::testing::soup(tris);
    auto topo = buildTopology(model.mesh);
    EXPECT_TRUE(topo.has_value());
    model.topology = std::move(*topo);
    return model;
}

} // namespace

TEST(ViewerSlice, CubeCutByFraction) {
    const Model model = modelOf(meshkit::testing::cubeTris());
    const Slice s = sliceModel(model, Axis::X, 0.5, true);
    EXPECT_DOUBLE_EQ(s.min, 0.0);
    EXPECT_DOUBLE_EQ(s.max, 1.0);
    EXPECT_DOUBLE_EQ(s.offset, 0.5);
    EXPECT_TRUE(s.error.empty());
    EXPECT_EQ(s.segmentFaces.size(), 8u);
    EXPECT_EQ(s.points.size(), 8u * 3u);
    EXPECT_TRUE(s.openPoints.empty());
    ASSERT_EQ(s.loopOffsets, (std::vector<std::uint32_t>{0, 8}));
    EXPECT_NEAR(s.loopAreas.front(), 1.0, 1e-12);
    EXPECT_NEAR(s.loopLengths.front(), 4.0, 1e-12);
}

TEST(ViewerSlice, HoleLeavesTwoOpenEnds) {
    auto tris = meshkit::testing::cubeTris();
    tris.pop_back();
    const Slice s = sliceModel(modelOf(tris), Axis::Z, 0.5, false);
    EXPECT_FALSE(s.error.empty());
    EXPECT_EQ(s.segmentFaces.size(), 7u);
    EXPECT_EQ(s.openPoints.size(), 2u);
    EXPECT_TRUE(s.loopAreas.empty());
}

TEST(ViewerSlice, PlaneOutsideTheMesh) {
    const Slice s = sliceModel(modelOf(meshkit::testing::cubeTris()), Axis::Y, 3.0, false);
    EXPECT_TRUE(s.error.empty());
    EXPECT_TRUE(s.segmentFaces.empty());
    EXPECT_EQ(s.loopOffsets, (std::vector<std::uint32_t>{0}));
}
