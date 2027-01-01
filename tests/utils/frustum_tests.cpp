#include <gamecoe/utils/frustum.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>
#include <testcoe.hpp>
#include <limits>

using namespace gamecoe;

namespace
{
    void expect_unit_normals(const frustum &f)
    {
        for (const glm::vec4 &plane : f.planes)
            EXPECT_NEAR(glm::length(glm::vec3(plane)), 1.0f, 1e-5f);
    }
} // namespace

//==============================================================================
//                  FrustumTests - frustum planes and sphere test
//==============================================================================

TESTCOE_DESCRIBE_SUITE(FrustumTests, "Frustum planes and sphere test");
class FrustumTests : public ::testing::Test
{
protected:
    // At z = 10 looking down -z, so the near plane is at z = 9 and the far plane at z = -10.
    const glm::mat4 view = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, -10.0f));
    const frustum perspective = frustum::from_matrix(glm::perspective(glm::radians(90.0f), 1.0f, 1.0f, 20.0f) * view);
    const frustum orthographic = frustum::from_matrix(glm::ortho(-4.0f, 4.0f, -2.0f, 2.0f, 1.0f, 20.0f) * view);
};

//==============================================================================
//                        Planes
//==============================================================================

TEST_F(FrustumTests, Planes)
{
    // Test 1: unit normals in both projections
    {
        expect_unit_normals(perspective);
        expect_unit_normals(orthographic);
    }

    // Test 2: a rotated camera with uneven sides still gives unit normals
    {
        const glm::mat4 rotated =
            glm::lookAt(glm::vec3(3.0f, 4.0f, 5.0f), glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        expect_unit_normals(frustum::from_matrix(glm::perspective(1.0f, 1.7f, 0.1f, 100.0f) * rotated));
    }

    // Test 3: w is the distance from the origin, the near plane is 9 in front of it and the far plane 10 behind it
    {
        for (const frustum &f : { perspective, orthographic })
        {
            EXPECT_NEAR(f.planes[4].z, -1.0f, 1e-5f);
            EXPECT_NEAR(f.planes[4].w, 9.0f, 1e-4f);
            EXPECT_NEAR(f.planes[5].z, 1.0f, 1e-5f);
            EXPECT_NEAR(f.planes[5].w, 10.0f, 1e-4f);
        }
    }

    // Test 4: a very large orthographic view keeps its planes
    {
        const frustum large = frustum::from_matrix(glm::ortho(-1e7f, 1e7f, -1e7f, 1e7f, -1e7f, 1e7f));
        expect_unit_normals(large);
        EXPECT_FALSE(large.intersects({ 2e7f, 0.0f, 0.0f }, 1.0f));
    }
}

//==============================================================================
//                        Sphere Test
//==============================================================================

TEST_F(FrustumTests, PerspectiveSphere)
{
    // Test 1: a point inside
    {
        EXPECT_TRUE(perspective.intersects(glm::vec3(0.0f), 0.0f));
        EXPECT_TRUE(perspective.intersects({ 9.0f, 9.0f, 0.0f }, 0.0f));
    }

    // Test 2: a point outside each of the six planes, the sides are at 10 when z is 0
    {
        EXPECT_FALSE(perspective.intersects({ -11.0f, 0.0f, 0.0f }, 0.0f));
        EXPECT_FALSE(perspective.intersects({ 11.0f, 0.0f, 0.0f }, 0.0f));
        EXPECT_FALSE(perspective.intersects({ 0.0f, -11.0f, 0.0f }, 0.0f));
        EXPECT_FALSE(perspective.intersects({ 0.0f, 11.0f, 0.0f }, 0.0f));
        EXPECT_FALSE(perspective.intersects({ 0.0f, 0.0f, 9.5f }, 0.0f));
        EXPECT_FALSE(perspective.intersects({ 0.0f, 0.0f, -11.0f }, 0.0f));
    }

    // Test 3: a sphere crossing a plane, the point is 1 / sqrt(2) away from the side plane
    {
        EXPECT_TRUE(perspective.intersects({ 11.0f, 0.0f, 0.0f }, 0.8f));
        EXPECT_FALSE(perspective.intersects({ 11.0f, 0.0f, 0.0f }, 0.6f));
        EXPECT_TRUE(perspective.intersects({ 0.0f, 0.0f, -11.0f }, 1.1f));
        EXPECT_FALSE(perspective.intersects({ 0.0f, 0.0f, -11.0f }, 0.9f));
    }
}

TEST_F(FrustumTests, OrthographicSphere)
{
    // Test 1: a point inside
    {
        EXPECT_TRUE(orthographic.intersects(glm::vec3(0.0f), 0.0f));
        EXPECT_TRUE(orthographic.intersects({ 3.9f, 1.9f, -9.0f }, 0.0f));
    }

    // Test 2: a point outside each of the six planes
    {
        EXPECT_FALSE(orthographic.intersects({ -4.5f, 0.0f, 0.0f }, 0.0f));
        EXPECT_FALSE(orthographic.intersects({ 4.5f, 0.0f, 0.0f }, 0.0f));
        EXPECT_FALSE(orthographic.intersects({ 0.0f, -2.5f, 0.0f }, 0.0f));
        EXPECT_FALSE(orthographic.intersects({ 0.0f, 2.5f, 0.0f }, 0.0f));
        EXPECT_FALSE(orthographic.intersects({ 0.0f, 0.0f, 9.5f }, 0.0f));
        EXPECT_FALSE(orthographic.intersects({ 0.0f, 0.0f, -11.0f }, 0.0f));
    }

    // Test 3: a sphere crossing a plane
    {
        EXPECT_TRUE(orthographic.intersects({ 4.5f, 0.0f, 0.0f }, 0.6f));
        EXPECT_FALSE(orthographic.intersects({ 4.5f, 0.0f, 0.0f }, 0.4f));
    }
}

//==============================================================================
//                        Special Values
//==============================================================================

TEST_F(FrustumTests, SpecialValues)
{
    // Test 1: an infinite far plane keeps far objects, the other planes still work
    {
        const frustum f = frustum::from_matrix(glm::infinitePerspective(glm::radians(90.0f), 1.0f, 1.0f) * view);

        for (int i = 0; i < 4; ++i)
            EXPECT_NEAR(f.planes[5][i], 0.0f, 1e-5f);
        EXPECT_TRUE(f.intersects({ 0.0f, 0.0f, -1e6f }, 1.0f));
        EXPECT_FALSE(f.intersects({ 0.0f, 0.0f, 20.0f }, 1.0f));
        EXPECT_FALSE(f.intersects({ 30.0f, 0.0f, 0.0f }, 1.0f));
    }

    // Test 2: NaN keeps the object visible
    {
        const float nan = std::numeric_limits<float>::quiet_NaN();
        EXPECT_TRUE(perspective.intersects(glm::vec3(nan), 1.0f));
        EXPECT_TRUE(perspective.intersects({ 100.0f, 0.0f, 0.0f }, nan));
        EXPECT_TRUE(frustum::from_matrix(glm::mat4(nan)).intersects(glm::vec3(0.0f), 1.0f));
    }

    // Test 3: a default frustum keeps everything
    {
        EXPECT_TRUE(frustum{}.intersects(glm::vec3(1000.0f), 0.0f));
    }
}
