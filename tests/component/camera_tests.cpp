#include <gamecoe/component/camera.hpp>
#include <glm/glm.hpp>
#include <gtest/gtest.h>
#include <type_traits>

using namespace gamecoe;

//==============================================================================
//                  CameraTests - camera component tests
//==============================================================================

class CameraTests : public ::testing::Test
{
protected:
    components::camera cam;
};

//==============================================================================
//                        Default State
//==============================================================================

TEST_F(CameraTests, DefaultState)
{
    // Test 1: perspective, 45 degrees, the whole window
    {
        EXPECT_EQ(cam.kind, components::projection::perspective);
        EXPECT_NEAR(cam.fov, glm::radians(45.0f), 1e-5f);
        EXPECT_NEAR(cam.size, 10.0f, 1e-5f);
        EXPECT_NEAR(cam.near_plane, 0.1f, 1e-5f);
        EXPECT_NEAR(cam.far_plane, 100.0f, 1e-5f);
        EXPECT_NEAR(cam.viewport.x, 0.0f, 1e-5f);
        EXPECT_NEAR(cam.viewport.y, 0.0f, 1e-5f);
        EXPECT_NEAR(cam.viewport.z, 1.0f, 1e-5f);
        EXPECT_NEAR(cam.viewport.w, 1.0f, 1e-5f);
    }

    // Test 2: standard layout
    {
        EXPECT_TRUE(std::is_standard_layout_v<components::camera>);
    }
}
