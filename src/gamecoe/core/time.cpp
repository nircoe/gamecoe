#include <gamecoe/core/time.hpp>
#include <GLFW/glfw3.h>

namespace
{
    float g_last_frame_time = -1.0f;
    float g_delta_time = 0.0f;
} // namespace

namespace gamecoe
{
    namespace internal
    {
        void update_delta_time()
        {
            float time = static_cast<float>(glfwGetTime());

            if (g_last_frame_time < 0.0f) g_last_frame_time = time;

            g_delta_time = time - g_last_frame_time;
            g_last_frame_time = time;
        }
    } // namespace internal

    float delta_time() noexcept
    {
        return g_delta_time;
    }
} // namespace gamecoe
