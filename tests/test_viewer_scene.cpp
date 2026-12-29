#include <gtest/gtest.h>

#include <string>

#include "meshkit/viewer/scene.hpp"
#include "json_check.hpp"

using meshkit::ErrorCode;
using meshkit::viewer::buildScene;

namespace {

// Orijinden uzakta, paylaşımsız iki üçgenlik kare (ortak köşegen iki kez yazılı).
const std::string kSquare =
    "v 1000000 0 0\nv 1000001 0 0\nv 1000001 1 0\n"
    "v 1000000 0 0\nv 1000001 1 0\nv 1000000 1 0\n"
    "v 5 5 5\n"                      // hiçbir yüz kullanmıyor
    "f 1 2 3\nf 4 5 6\n";

} // namespace

TEST(ViewerScene, UsesWeldedTopologyForEdgesAndPoints) {
    const auto scene = buildScene(kSquare, "square.obj");
    ASSERT_TRUE(scene.has_value()) << scene.error().message;
    EXPECT_EQ(scene->positions.size(), 7u * 3u);
    EXPECT_EQ(scene->triangles.size(), 2u * 3u);
    EXPECT_EQ(scene->edges.size(), 5u * 2u);
    EXPECT_EQ(scene->points.size(), 4u);
}

TEST(ViewerScene, CentersPositionsAndIgnoresUnusedVerticesInBounds) {
    const auto scene = buildScene(kSquare, "square.obj");
    ASSERT_TRUE(scene.has_value());
    EXPECT_DOUBLE_EQ(scene->origin[0], 1000000.5);
    EXPECT_DOUBLE_EQ(scene->origin[1], 0.5);
    EXPECT_DOUBLE_EQ(scene->halfSize[0], 0.5);
    EXPECT_DOUBLE_EQ(scene->halfSize[2], 0.0);
    EXPECT_FLOAT_EQ(scene->positions[0], -0.5f);
}

TEST(ViewerScene, ReportIsTheSameJsonSchemaAsTheCli) {
    const auto scene = buildScene(kSquare, "square.obj");
    ASSERT_TRUE(scene.has_value());
    EXPECT_TRUE(meshkit::testing::JsonParser::parse(scene->reportJson).has_value());
    EXPECT_NE(scene->reportJson.find("\"boundary_edge_count\""), std::string::npos);
}

TEST(ViewerScene, ErrorsComeFromTheImporter) {
    const auto unknown = buildScene("", "model.ply");
    ASSERT_FALSE(unknown.has_value());
    EXPECT_EQ(unknown.error().code, ErrorCode::UnsupportedFormat);
    const auto broken = buildScene("not an stl", "model.stl");
    ASSERT_FALSE(broken.has_value());
    EXPECT_EQ(broken.error().code, ErrorCode::MalformedFile);
}
