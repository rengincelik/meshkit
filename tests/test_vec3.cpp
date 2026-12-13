#include <gtest/gtest.h>
#include "meshkit/math/vec3.hpp"

using meshkit::Vec3d;

TEST(Vec3, Dot) {
    EXPECT_DOUBLE_EQ(dot(Vec3d{1, 2, 3}, Vec3d{4, -5, 6}), 12.0);
}

TEST(Vec3, CrossOfBasisVectors) {
    Vec3d c = cross(Vec3d{1, 0, 0}, Vec3d{0, 1, 0});
    EXPECT_EQ(c, (Vec3d{0, 0, 1}));
}

TEST(Vec3, CrossIsAntiCommutative) {
    Vec3d a{1, 2, 3}, b{-2, 0.5, 4};
    EXPECT_EQ(cross(a, b), cross(b, a) * -1.0);
}

TEST(Vec3, Norm) {
    EXPECT_DOUBLE_EQ(norm(Vec3d{3, 4, 0}), 5.0);
}
