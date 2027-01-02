#include <gamecoe/utils/geometry.hpp>
#include <glm/glm.hpp>
#include <gtest/gtest.h>
#include <testcoe.hpp>
#include <cstddef>

using namespace gamecoe;

//==============================================================================
//                    GeometryTests - shape geometry tests
//==============================================================================

TESTCOE_DESCRIBE_SUITE(GeometryTests, "Shape geometry tests");
class GeometryTests : public ::testing::Test
{
};

//==============================================================================
//                        Box Winding
//==============================================================================

TEST_F(GeometryTests, BoxTrianglesFaceOutward)
{
    constexpr auto vertices = geometry::box::vertices();
    constexpr auto indices = geometry::box::indices();

    for (std::size_t i = 0; i < indices.size(); i += 3)
    {
        const glm::vec3 a = vertices[indices[i]];
        const glm::vec3 b = vertices[indices[i + 1]];
        const glm::vec3 c = vertices[indices[i + 2]];

        // The box is centered on the origin, so a + b + c points from the center to the triangle.
        EXPECT_GT(glm::dot(glm::cross(b - a, c - a), a + b + c), 0.0f) << "triangle " << i / 3;
    }
}
