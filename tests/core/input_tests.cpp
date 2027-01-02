#include <gamecoe/core/input.hpp>
#include <support/test_utils.hpp>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <gtest/gtest.h>
#include <testcoe.hpp>
#include <utility>

using namespace gamecoe;

//==============================================================================
//                    InputTests - frame input state tests
//==============================================================================

namespace
{
    void send_key(int key_, int action)
    {
        input::internal::key_callback(nullptr, key_, 0, action, 0);
    }

    void send_mouse_button(int button, int action)
    {
        input::internal::mouse_button_callback(nullptr, button, action, 0);
    }
} // namespace

TESTCOE_DESCRIBE_SUITE(InputTests, "Keyboard and mouse input state tests");
class InputTests : public ::testing::Test
{
protected:
    static void SetUpTestSuite() { test_utils::init_headless_gl(); }
    static void TearDownTestSuite() { glfwTerminate(); }
};

//==============================================================================
//                        Pressed, Released, Down, Up
//==============================================================================

TEST_F(InputTests, KeyStateOverFrames)
{
    // Test 1: press frame
    {
        input::internal::update();
        send_key(GLFW_KEY_A, GLFW_PRESS);

        EXPECT_TRUE(input::pressed(input::key::a));
        EXPECT_FALSE(input::released(input::key::a));
        EXPECT_TRUE(input::down(input::key::a));
        EXPECT_FALSE(input::up(input::key::a));
        input::internal::end_frame();
    }

    // Test 2: held frame, a repeat action keeps the key down without pressing again
    {
        input::internal::update();
        send_key(GLFW_KEY_A, GLFW_REPEAT);

        EXPECT_FALSE(input::pressed(input::key::a));
        EXPECT_FALSE(input::released(input::key::a));
        EXPECT_TRUE(input::down(input::key::a));
        EXPECT_FALSE(input::up(input::key::a));
        input::internal::end_frame();
    }

    // Test 3: release frame
    {
        input::internal::update();
        send_key(GLFW_KEY_A, GLFW_RELEASE);

        EXPECT_FALSE(input::pressed(input::key::a));
        EXPECT_TRUE(input::released(input::key::a));
        EXPECT_FALSE(input::down(input::key::a));
        EXPECT_TRUE(input::up(input::key::a));
        input::internal::end_frame();
    }

    // Test 4: idle frame after the release
    {
        input::internal::update();

        EXPECT_FALSE(input::pressed(input::key::a));
        EXPECT_FALSE(input::released(input::key::a));
        EXPECT_FALSE(input::down(input::key::a));
        EXPECT_TRUE(input::up(input::key::a));
        input::internal::end_frame();
    }
}

TEST_F(InputTests, MouseButtonStateOverFrames)
{
    // Test 1: press frame
    {
        input::internal::update();
        send_mouse_button(GLFW_MOUSE_BUTTON_RIGHT, GLFW_PRESS);

        EXPECT_TRUE(input::pressed(input::mouse_button::right));
        EXPECT_FALSE(input::released(input::mouse_button::right));
        EXPECT_TRUE(input::down(input::mouse_button::right));
        EXPECT_FALSE(input::up(input::mouse_button::right));
        input::internal::end_frame();
    }

    // Test 2: held frame
    {
        input::internal::update();

        EXPECT_FALSE(input::pressed(input::mouse_button::right));
        EXPECT_FALSE(input::released(input::mouse_button::right));
        EXPECT_TRUE(input::down(input::mouse_button::right));
        EXPECT_FALSE(input::up(input::mouse_button::right));
        input::internal::end_frame();
    }

    // Test 3: release frame
    {
        input::internal::update();
        send_mouse_button(GLFW_MOUSE_BUTTON_RIGHT, GLFW_RELEASE);

        EXPECT_FALSE(input::pressed(input::mouse_button::right));
        EXPECT_TRUE(input::released(input::mouse_button::right));
        EXPECT_FALSE(input::down(input::mouse_button::right));
        EXPECT_TRUE(input::up(input::mouse_button::right));
        input::internal::end_frame();
    }

    // Test 4: idle frame after the release
    {
        input::internal::update();

        EXPECT_FALSE(input::released(input::mouse_button::right));
        EXPECT_TRUE(input::up(input::mouse_button::right));
        input::internal::end_frame();
    }
}

//==============================================================================
//                        Events Between Frames
//==============================================================================

TEST_F(InputTests, EventsBetweenFrames)
{
    // Test 1: a press that arrives before update() is pressed in that frame
    {
        send_key(GLFW_KEY_B, GLFW_PRESS);
        send_mouse_button(GLFW_MOUSE_BUTTON_LEFT, GLFW_PRESS);
        input::internal::update();

        EXPECT_TRUE(input::pressed(input::key::b));
        EXPECT_TRUE(input::pressed(input::mouse_button::left));
        input::internal::end_frame();
    }

    // Test 2: a release that arrives before update() is released in that frame
    {
        send_key(GLFW_KEY_B, GLFW_RELEASE);
        send_mouse_button(GLFW_MOUSE_BUTTON_LEFT, GLFW_RELEASE);
        input::internal::update();

        EXPECT_TRUE(input::released(input::key::b));
        EXPECT_TRUE(input::released(input::mouse_button::left));
        input::internal::end_frame();
    }
}

TEST_F(InputTests, MouseDeltaBetweenFrames)
{
    GLFWwindow *window = glfwCreateWindow(320, 240, "InputTests.MouseDeltaBetweenFrames", nullptr, nullptr);
    SKIP_IF_NOT(window, "glfwCreateWindow() failed - no display available");

    int width = 0, height = 0;
    glfwGetWindowSize(window, &width, &height);

    input::internal::mouse_position_callback(window, 10.0, 20.0);
    input::internal::update();
    input::internal::end_frame();

    // Test 1: a move that arrives before update() is in this frame's delta
    {
        input::internal::mouse_position_callback(window, 40.0, 60.0);
        input::internal::update();

        EXPECT_NEAR(input::mouse_delta().x, 30.0f, 1e-5f);
        EXPECT_NEAR(input::mouse_delta().y, 40.0f, 1e-5f);
        EXPECT_NEAR(input::mouse_delta_normalized().x, 30.0f / width, 1e-5f);
        EXPECT_NEAR(input::mouse_delta_normalized().y, 40.0f / height, 1e-5f);
        input::internal::end_frame();
    }

    // Test 2: the delta is zero on the next frame without a move
    {
        input::internal::update();

        EXPECT_NEAR(input::mouse_delta().x, 0.0f, 1e-5f);
        EXPECT_NEAR(input::mouse_delta().y, 0.0f, 1e-5f);
        EXPECT_NEAR(input::mouse_delta_normalized().x, 0.0f, 1e-5f);
        EXPECT_NEAR(input::mouse_delta_normalized().y, 0.0f, 1e-5f);
        input::internal::end_frame();
    }

    glfwDestroyWindow(window);
}

//==============================================================================
//                        Unsupported Input
//==============================================================================

TEST_F(InputTests, UnsupportedInput)
{
    // Test 1: an unsupported key or mouse button changes nothing
    {
        input::internal::update();
        send_key(GLFW_KEY_F25, GLFW_PRESS);
        send_key(GLFW_KEY_UNKNOWN, GLFW_PRESS);
        send_mouse_button(GLFW_MOUSE_BUTTON_4, GLFW_PRESS);

        for (int i = 0; i <= std::to_underlying(input::key::num_lock); ++i)
            EXPECT_TRUE(input::up(static_cast<input::key>(i)));
        EXPECT_TRUE(input::up(input::mouse_button::left));
        EXPECT_TRUE(input::up(input::mouse_button::middle));
        EXPECT_TRUE(input::up(input::mouse_button::right));
        input::internal::end_frame();
    }

    // Test 2: a query outside the enum answers as not pressed
    {
        for (const int value : { -1, 1000 })
        {
            const auto key_ = static_cast<input::key>(value);
            const auto button = static_cast<input::mouse_button>(value);

            EXPECT_FALSE(input::pressed(key_));
            EXPECT_FALSE(input::released(key_));
            EXPECT_FALSE(input::down(key_));
            EXPECT_TRUE(input::up(key_));
            EXPECT_FALSE(input::pressed(button));
            EXPECT_FALSE(input::released(button));
            EXPECT_FALSE(input::down(button));
            EXPECT_TRUE(input::up(button));
        }
    }
}
