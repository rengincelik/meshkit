#include <gtest/gtest.h>

#include <algorithm>
#include <string>

#include "meshkit/viewer/scene.hpp"
#include "meshkit/viewer/weld.hpp"
#include "mesh_fixtures.hpp"

using namespace meshkit::viewer;

namespace {

// viewer/web/near_miss.obj ile aynı geometri.
Model nearMiss() {
    const std::string obj =
        "v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0.000001 0 0\nv 1 1.000005 0\nv 0 1 0\n"
        "f 1 2 3\nf 4 5 6\n";
    Model model;
    EXPECT_TRUE(buildScene(obj, "near_miss.obj", &model).has_value());
    return model;
}

Model cubeSoup() {
    Model model;
    model.mesh = meshkit::testing::soup(meshkit::testing::cubeTris());
    auto topology = meshkit::buildTopology(model.mesh);
    EXPECT_TRUE(topology.has_value());
    model.topology = std::move(*topology);
    return model;
}

} // namespace

TEST(ViewerWeld, MergesInsideToleranceAndKeepsNearMissSeparate) {
    const auto region = weldRegion(nearMiss(), 0, 100);
    ASSERT_TRUE(region.has_value());
    ASSERT_EQ(region->steps.size(), 6u);
    const WeldStep& merged = region->steps[3];
    EXPECT_FALSE(merged.creates);
    EXPECT_EQ(merged.representative, 0u);
    EXPECT_NEAR(merged.distance, 1e-6, 1e-12);
    const WeldStep& miss = region->steps[4];
    EXPECT_TRUE(miss.creates);
    ASSERT_TRUE(miss.nearest.has_value());
    EXPECT_EQ(*miss.nearest, 2u);
    EXPECT_NEAR(miss.nearestDistance, 5e-6, 1e-12);
    EXPECT_GT(miss.nearestDistance, region->tolerance);
}

TEST(ViewerWeld, ReplayReproducesTheTopologyTables) {
    const Model model = cubeSoup();
    const auto region = weldRegion(model, 0, 100);
    ASSERT_TRUE(region.has_value());
    EXPECT_TRUE(region->wholeMesh);
    ASSERT_EQ(region->steps.size(), 36u);
    std::uint32_t created = 0;
    for (const WeldStep& step : region->steps) {
        EXPECT_EQ(step.welded, model.topology.weldedIndex[step.rawVertex]);
        // Yeni welded indeksler ham vertex sırasıyla verilir.
        if (step.creates) EXPECT_EQ(step.welded, created++);
        else EXPECT_LT(step.welded, created);
    }
    EXPECT_EQ(created, 8u);
}

TEST(ViewerWeld, LargeMeshIsLimitedToTheNeighbourhoodOfTheSeed) {
    const Model model = cubeSoup();
    const auto region = weldRegion(model, 5, 3);
    ASSERT_TRUE(region.has_value());
    EXPECT_FALSE(region->wholeMesh);
    EXPECT_EQ(region->faces.size(), 3u);
    EXPECT_NE(std::find(region->faces.begin(), region->faces.end(), 5u), region->faces.end());
    EXPECT_EQ(region->steps.size(), 9u);
    EXPECT_EQ(region->triangles.size(), 3u);
}

TEST(ViewerWeld, InvalidRequestsAreEmpty) {
    const Model model = cubeSoup();
    EXPECT_FALSE(weldRegion(model, 12, 10).has_value());
    EXPECT_FALSE(weldRegion(model, 0, 0).has_value());
}
