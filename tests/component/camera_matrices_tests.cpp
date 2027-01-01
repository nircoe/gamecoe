#include <gamecoe/component/camera_matrices.hpp>
#include <gamecoe/utils/frustum.hpp>
#include <support/test_utils.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <gtest/gtest.h>
#include <testcoe.hpp>
#include <cstddef>

using namespace gamecoe;
using namespace test_utils;

//==============================================================================
//             CameraMatricesTests - camera matrices component tests
//==============================================================================

TESTCOE_DESCRIBE_SUITE(CameraMatricesTests, "Camera matrices component tests");
class CameraMatricesTests : public ::testing::Test
{
protected:
    components::camera_matrices matrices;
};

//==============================================================================
//                        Default State
//==============================================================================

TEST_F(CameraMatricesTests, DefaultState)
{
    // Test 1: identity matrices and the whole window
    {
        expect_mat4_near(matrices.view, glm::mat4(1.0f));
        expect_mat4_near(matrices.projection, glm::mat4(1.0f));
        expect_vec4_near(matrices.viewport, { 0.0f, 0.0f, 1.0f, 1.0f });
    }
}

//==============================================================================
//                        View Projection and Frustum
//==============================================================================

TEST_F(CameraMatricesTests, ViewProjectionAndFrustum)
{
    matrices.view = glm::lookAt(glm::vec3(3.0f, 4.0f, 5.0f), glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    matrices.projection = glm::perspective(1.0f, 1.5f, 0.1f, 100.0f);

    // Test 1: the view is applied first
    {
        const glm::mat4 wrong = matrices.view * matrices.projection;
        EXPECT_GT(glm::length(wrong[0] - matrices.view_projection()[0]), 0.1f);
        expect_mat4_near(matrices.view_projection(), matrices.projection * matrices.view);
    }

    // Test 2: compute_frustum() matches from_matrix() near the origin
    {
        const frustum actual = matrices.compute_frustum();
        const frustum expected = frustum::from_matrix(matrices.view_projection());
        for (std::size_t i = 0; i < expected.planes.size(); ++i)
            expect_vec4_near(actual.planes[i], expected.planes[i], 1e-2f);
    }

    // Test 3: a scaled view still gives unit normals
    {
        matrices.view = glm::scale(matrices.view, glm::vec3(2.0f));
        for (const glm::vec4 &plane : matrices.compute_frustum().planes)
            EXPECT_NEAR(glm::length(glm::vec3(plane)), 1.0f, 1e-5f);
    }
}

TEST_F(CameraMatricesTests, FrustumFarFromTheOrigin)
{
    const glm::vec3 position(1e6f);
    matrices.projection = glm::perspective(glm::radians(45.0f), 16.0f / 9.0f, 0.1f, 100.0f);

    int wrong_from_view_projection = 0;
    for (int degrees = 0; degrees < 360; degrees += 15)
    {
        const glm::quat rotation =
            glm::angleAxis(glm::radians(static_cast<float>(degrees)), glm::normalize(glm::vec3(1.0f, 2.0f, 0.0f)));
        const glm::vec3 forward = rotation * glm::vec3(0.0f, 0.0f, -1.0f);
        const glm::vec3 up = rotation * glm::vec3(0.0f, 1.0f, 0.0f);
        matrices.view = glm::translate(glm::lookAt(glm::vec3(0.0f), forward, up), -position);

        const glm::vec3 inside = position + forward * 90.0f;
        const glm::vec3 outside = position + forward * 110.0f;
        const frustum combined = frustum::from_matrix(matrices.view_projection());
        if (!combined.intersects(inside, 0.5f) || combined.intersects(outside, 0.5f)) ++wrong_from_view_projection;

        // Test 1: the far plane stays at 100 units
        {
            const frustum result = matrices.compute_frustum();
            EXPECT_TRUE(result.intersects(inside, 0.5f)) << degrees;
            EXPECT_FALSE(result.intersects(outside, 0.5f)) << degrees;
        }
    }

    // Test 2: planes taken from view_projection get some of these wrong
    {
        EXPECT_GT(wrong_from_view_projection, 0);
    }
}
