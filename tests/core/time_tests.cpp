#include <gamecoe/core/time.hpp>
#include <support/test_utils.hpp>
#include <GLFW/glfw3.h>
#include <gtest/gtest.h>
#include <testcoe.hpp>

using namespace gamecoe;

//==============================================================================
//                    TimeTests - frame time tests
//==============================================================================

TESTCOE_DESCRIBE_SUITE(TimeTests, "Frame time tests");
class TimeTests : public ::testing::Test
{
protected:
    void SetUp() override { SKIP_IF_NOT(glfwInit(), "glfwInit() failed - no display available"); }

    void TearDown() override
    {
        glfwSetTime(0.0);
        internal::reset_delta_time();
        glfwTerminate();
    }
};

//==============================================================================
//                        Delta Time
//==============================================================================

TEST_F(TimeTests, DeltaTimeStaysExactAfterLongRunTime)
{
    constexpr double RUN_TIME = 100.0 * 60.0 * 60.0;
    constexpr double FRAME_TIME = 1.0 / 144.0;

    glfwSetTime(RUN_TIME);
    internal::update_delta_time();
    glfwSetTime(RUN_TIME + FRAME_TIME);
    internal::update_delta_time();

    EXPECT_NEAR(delta_time(), static_cast<float>(FRAME_TIME), 0.003f);
}
