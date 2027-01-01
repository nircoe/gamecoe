#include <gamecoe/core/time.hpp>
#include <GLFW/glfw3.h>

namespace
{
    double g_last_frame_time = -1.0;
    float g_delta_time = 0.0f;
} // namespace

namespace gamecoe
{
    namespace internal
    {
        void update_delta_time()
        {
            double time = glfwGetTime();

            if (g_last_frame_time < 0.0) g_last_frame_time = time;

            g_delta_time = static_cast<float>(time - g_last_frame_time);
            g_last_frame_time = time;
        }

        void reset_delta_time()
        {
            g_last_frame_time = -1.0;
            g_delta_time = 0.0f;
        }
    } // namespace internal

    float delta_time() noexcept
    {
        return g_delta_time;
    }
} // namespace gamecoe
