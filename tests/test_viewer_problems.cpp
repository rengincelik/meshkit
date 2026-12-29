#include <gtest/gtest.h>

#include <fstream>
#include <iterator>
#include <string>

#include "meshkit/analysis/validation.hpp"
#include "meshkit/viewer/problems.hpp"
#include "meshkit/viewer/scene.hpp"

using namespace meshkit;
using namespace meshkit::viewer;

namespace {

Model load(const std::string& name) {
    std::ifstream in(std::string(MESHKIT_TEST_DATA_DIR) + "/" + name, std::ios::binary);
    const std::string bytes{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    Model model;
    EXPECT_TRUE(buildScene(bytes, name, &model).has_value()) << name;
    return model;
}

double metric(const AnalysisResult& r, const std::string& name) {
    for (const auto& m : r.metrics) {
        if (m.name == name) return m.value;
    }
    return -1.0;
}

} // namespace

// Vurgulanan sayılar validation'ın raporladıklarıyla aynı olmalı.
TEST(ViewerProblems, CountsMatchValidationMetrics) {
    for (const char* name : {"damaged.obj", "open_cube.stl", "non_manifold.stl",
                             "flipped_face.stl", "degenerate.stl", "cube_binary.stl"}) {
        SCOPED_TRACE(name);
        const Model model = load(name);
        const auto report = ValidationAnalysis{}.run({model.mesh, model.topology});
        ASSERT_TRUE(report.has_value());
        const Problems p = findProblems(model);
        EXPECT_EQ(static_cast<double>(p.boundaryEdges.size() / 2), metric(*report, "boundary_edge_count"));
        EXPECT_EQ(static_cast<double>(p.nonManifoldEdges.size() / 2),
                  metric(*report, "non_manifold_edge_count"));
        EXPECT_EQ(static_cast<double>(p.windingEdges.size() / 2),
                  metric(*report, "inconsistent_winding_edge_count"));
        EXPECT_EQ(static_cast<double>(p.degenerateFaces.size() / 3),
                  metric(*report, "degenerate_triangle_count"));
        EXPECT_EQ(static_cast<double>(p.components.count), metric(*report, "component_count"));
    }
}

TEST(ViewerProblems, SampleHasEveryCategory) {
    const Problems p = findProblems(load("damaged.obj"));
    EXPECT_FALSE(p.boundaryEdges.empty());
    EXPECT_FALSE(p.nonManifoldEdges.empty());
    EXPECT_FALSE(p.windingEdges.empty());
    EXPECT_FALSE(p.windingFaces.empty());
    EXPECT_FALSE(p.degenerateFaces.empty());
    EXPECT_EQ(p.components.count, 3u);
    EXPECT_EQ(p.components.ofFace.front(), 0u);
}
