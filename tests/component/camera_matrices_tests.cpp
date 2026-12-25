#include <gamecoe/component/camera_matrices.hpp>
#include <gamecoe/utils/frustum.hpp>
#include <support/test_utils.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>
#include <cstddef>
#include <type_traits>

using namespace gamecoe;
using namespace test_utils;

namespace
{
    void expect_vec4_near(const glm::vec4 &actual, const glm::vec4 &expected, float epsilon = 1e-5f)
    {
        EXPECT_NEAR(actual.x, expected.x, epsilon);
        EXPECT_NEAR(actual.y, expected.y, epsilon);
        EXPECT_NEAR(actual.z, expected.z, epsilon);
        EXPECT_NEAR(actual.w, expected.w, epsilon);
    }
} // namespace

//==============================================================================
//             CameraMatricesTests - camera matrices component tests
//==============================================================================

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

    // Test 2: standard layout
    {
        EXPECT_TRUE(std::is_standard_layout_v<components::camera_matrices>);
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

    // Test 2: compute_frustum() matches from_matrix()
    {
        const frustum actual = matrices.compute_frustum();
        const frustum expected = frustum::from_matrix(matrices.view_projection());
        for (std::size_t i = 0; i < expected.planes.size(); ++i)
            expect_vec4_near(actual.planes[i], expected.planes[i]);
    }
}
