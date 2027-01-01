#include <gamecoe/core/window.hpp>
#include <support/test_utils.hpp>
#include <GLFW/glfw3.h>
#include <gtest/gtest.h>
#include <testcoe.hpp>
#include <cstdint>
#include <utility>

using namespace gamecoe;

#define SKIP_IF_NO_WINDOW(result)                                                                                      \
    SKIP_IF_NOT((result).has_value(), "window::create() failed - no display/GL context available")

//==============================================================================
//                    WindowTests - window class tests
//==============================================================================

TESTCOE_DESCRIBE_SUITE(WindowTests, "Window class tests");
class WindowTests : public ::testing::Test
{
protected:
    static void SetUpTestSuite() { test_utils::init_headless_gl(); }
    static void TearDownTestSuite() { glfwTerminate(); }
};

//==============================================================================
//                        Aspect Ratio
//==============================================================================

TEST_F(WindowTests, AspectRatio)
{
    // Test 1: 800x600
    {
        auto result = window::create("WindowTests.AspectRatio.1", 800, 600);
        SKIP_IF_NO_WINDOW(result);

        EXPECT_FLOAT_EQ(result->aspect_ratio(), 800.0f / 600.0f);
    }

    // Test 2: 640x360
    {
        auto result = window::create("WindowTests.AspectRatio.2", 640, 360);
        SKIP_IF_NO_WINDOW(result);

        EXPECT_FLOAT_EQ(result->aspect_ratio(), 640.0f / 360.0f);
    }
}

//==============================================================================
//                        Framebuffer Size
//==============================================================================

TEST_F(WindowTests, FramebufferSize)
{
    auto result = window::create("WindowTests.FramebufferSize", 640, 360);
    SKIP_IF_NO_WINDOW(result);

    int width = 0, height = 0;
    glfwGetFramebufferSize(glfwGetCurrentContext(), &width, &height);

    EXPECT_EQ(result->width(), static_cast<std::uint32_t>(width));
    EXPECT_EQ(result->height(), static_cast<std::uint32_t>(height));
}

//==============================================================================
//                        Close
//==============================================================================

TEST_F(WindowTests, Close)
{
    auto result = window::create("WindowTests.Close", 320, 240);
    SKIP_IF_NO_WINDOW(result);

    EXPECT_TRUE(result->active());
    result->close();
    EXPECT_FALSE(result->active());
}

//==============================================================================
//                        Move Construction
//==============================================================================

TEST_F(WindowTests, MoveConstruction)
{
    auto result = window::create("WindowTests.MoveConstruction", 640, 480);
    SKIP_IF_NO_WINDOW(result);

    window moved(std::move(*result));

    EXPECT_FLOAT_EQ(moved.aspect_ratio(), 640.0f / 480.0f);
}

//==============================================================================
//                        Move Assignment (double-destroy regression guard)
//==============================================================================

TEST_F(WindowTests, MoveAssignmentNoDoubleDestroy)
{
    auto result1 = window::create("WindowTests.MoveAssignmentNoDoubleDestroy.1", 320, 240);
    SKIP_IF_NO_WINDOW(result1);

    auto result2 = window::create("WindowTests.MoveAssignmentNoDoubleDestroy.2", 800, 600);
    SKIP_IF_NO_WINDOW(result2);

    window w1(std::move(*result1));
    window w2(std::move(*result2));

    w1 = std::move(w2);
    w1.active();

    // Different sizes so this proves state actually transferred, not just that nothing
    // crashed. The still-implicit part: a clean return here lets both destructors run at
    // scope exit without a double glfwDestroyWindow() on the same GLFWwindow*.
    EXPECT_FLOAT_EQ(w1.aspect_ratio(), 800.0f / 600.0f);
}
