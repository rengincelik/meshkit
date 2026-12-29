#include <gtest/gtest.h>

#include <string>

#include "meshkit/viewer/scene.hpp"

using meshkit::EdgeKind;
using meshkit::Vec3d;
using namespace meshkit::viewer;

namespace {

// (10, 0, 0) köşesinde iki üçgenlik kare; ortak köşegen iki kez yazılı.
Model square() {
    const std::string obj =
        "v 10 0 0\nv 12 0 0\nv 12 2 0\n"
        "v 10 0 0\nv 12 2 0\nv 10 2 0\n"
        "f 1 2 3\nf 4 5 6\n";
    Model model;
    EXPECT_TRUE(buildScene(obj, "square.obj", &model).has_value());
    return model;
}

} // namespace

TEST(ViewerInspect, FaceReportsAreaNormalAndBothIndexKinds) {
    const Model model = square();
    const auto face = inspectFace(model, 1);
    ASSERT_TRUE(face.has_value());
    EXPECT_DOUBLE_EQ(face->area, 2.0);
    ASSERT_TRUE(face->normal.has_value());
    EXPECT_DOUBLE_EQ(face->normal->z, 1.0);
    EXPECT_EQ(face->rawVertices[0], 3u);
    EXPECT_EQ(face->vertices[0], 0u);
    EXPECT_EQ(face->corners[0], (Vec3d{10, 0, 0}));
    EXPECT_EQ(face->edges.size(), 3u);
}

TEST(ViewerInspect, SharedEdgeIsInteriorWithTwoOppositeUses) {
    const Model model = square();
    const auto id = findEdge(model, 2, 0);
    ASSERT_TRUE(id.has_value());
    const auto edge = inspectEdge(model, *id);
    ASSERT_TRUE(edge.has_value());
    EXPECT_EQ(edge->kind, EdgeKind::Interior);
    ASSERT_EQ(edge->uses.size(), 2u);
    EXPECT_NE(edge->uses[0].forward, edge->uses[1].forward);
    EXPECT_NEAR(edge->length, 2.8284271247461903, 1e-12);
}

TEST(ViewerInspect, VertexListsRawCopiesAndNeighbours) {
    const Model model = square();
    const auto vertex = inspectVertex(model, 0);
    ASSERT_TRUE(vertex.has_value());
    EXPECT_EQ(vertex->rawCopies, (std::vector<std::uint32_t>{0, 3}));
    EXPECT_EQ(vertex->faces.size(), 2u);
    EXPECT_EQ(vertex->edges.size(), 3u);
}

TEST(ViewerInspect, PickingUsesPointsRelativeToTheOrigin) {
    const Model model = square();   // origin = (11, 1, 0)
    // Yüz 0'ın alt kenarına yakın bir nokta: model (11, 0.1, 0).
    const auto edge = nearestEdge(model, 0, Vec3d{0.0, -0.9, 0.0});
    EXPECT_EQ(edge, findEdge(model, 0, 1));
    EXPECT_EQ(nearestVertex(model, 0, Vec3d{0.9, -0.9, 0.0}), 1u);
}

TEST(ViewerInspect, CollapsedFaceHasNoEdgesOrNormal) {
    Model model;
    ASSERT_TRUE(buildScene("v 0 0 0\nv 1 0 0\nf 1 2 2\n", "line.obj", &model).has_value());
    const auto face = inspectFace(model, 0);
    ASSERT_TRUE(face.has_value());
    EXPECT_TRUE(face->collapsed);
    EXPECT_TRUE(face->edges.empty());
    EXPECT_FALSE(face->normal.has_value());
    EXPECT_FALSE(nearestEdge(model, 0, Vec3d{}).has_value());
}

TEST(ViewerInspect, OutOfRangeIdsAreEmpty) {
    const Model model = square();
    EXPECT_FALSE(inspectFace(model, 2).has_value());
    EXPECT_FALSE(inspectEdge(model, 99).has_value());
    EXPECT_FALSE(inspectVertex(model, 4).has_value());
    EXPECT_FALSE(findEdge(model, 1, 3).has_value());
}
