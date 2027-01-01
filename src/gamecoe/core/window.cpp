#include <gamecoe/core/input.hpp>
#include <gamecoe/core/window.hpp>
#include <gamecoe/utils/error_handler.hpp>
#include <gamecoe_config.hpp>
#include <cstdio>
#include <utility>

#if GAMECOE_LOGGING
    #include <logcoe.hpp>
#endif

#if GAMECOE_USE_OPENGL
    #include <glad/gl.h>
#endif

#include <GLFW/glfw3.h>

#if GAMECOE_USE_OPENGL
    #if GAMECOE_PROFILE_CORE
        #define GAMECOE_GRAPHICS_PROFILE GLFW_OPENGL_CORE_PROFILE
    #elif GAMECOE_PROFILE_COMPAT
        #define GAMECOE_GRAPHICS_PROFILE GLFW_OPENGL_COMPAT_PROFILE
    #else
        #define GAMECOE_GRAPHICS_PROFILE
    #endif
#endif

namespace
{
    void glfw_error_callback(int error_code, const char *description)
    {
        std::fprintf(stderr, "GLFW error %d: %s\n", error_code, description);
    }
} // namespace

namespace gamecoe
{
    void window::framebuffer_size_callback(int width, int height)
    {
        if (width == 0 || height == 0)
        {
            logcoe::debug("window::framebuffer_size_callback(): zero-sized framebuffer, ignoring");
            return;
        }

        m_width = width;
        m_height = height;

#if GAMECOE_USE_OPENGL
        glViewport(0, 0, width, height);
#endif
    }

    window::window(GLFWwindow *glfw_window, const std::string &title, std::uint32_t width, std::uint32_t height)
        : m_window(glfw_window), m_title(title), m_width(width), m_height(height), m_first_frame(true)
    {
        glfwSetWindowUserPointer(m_window, this);

        glfwSetFramebufferSizeCallback(m_window, [](GLFWwindow *glfw_window, int width, int height)
        {
            window *window_ptr = static_cast<window *>(glfwGetWindowUserPointer(glfw_window));
            GAMECOE_ASSERT_GUARD(window_ptr, "window::framebuffer_size_callback(): user pointer is null");
            window_ptr->framebuffer_size_callback(width, height);
        });
        glfwSetCursorPosCallback(m_window, input::internal::mouse_position_callback);
        glfwSetKeyCallback(m_window, input::internal::key_callback);
        glfwSetMouseButtonCallback(m_window, input::internal::mouse_button_callback);
    }

    window::window(window &&other) noexcept
        : m_window(other.m_window), m_title(std::move(other.m_title)), m_width(other.m_width), m_height(other.m_height),
          m_first_frame(other.m_first_frame)
    {
        other.m_window = nullptr;

        // resize callback dereferences the stored user pointer as window*, must point at the surviving object
        if (m_window) glfwSetWindowUserPointer(m_window, this);
    }

    window &window::operator=(window &&other) noexcept
    {
        if (this == &other) return *this;

        if (m_window)
        {
            glfwSetWindowUserPointer(m_window, nullptr);
            glfwDestroyWindow(m_window);
        }

        m_window = other.m_window;
        m_title = std::move(other.m_title);
        m_width = other.m_width;
        m_height = other.m_height;
        m_first_frame = other.m_first_frame;

        other.m_window = nullptr;

        // resize callback dereferences the stored user pointer as window*, must point at the surviving object
        if (m_window) glfwSetWindowUserPointer(m_window, this);

        return *this;
    }

    window::~window()
    {
        if (!m_window) return;

        glfwSetWindowUserPointer(m_window, nullptr);
        glfwDestroyWindow(m_window);
    }

    std::expected<window, error> window::create(const std::string &title, std::uint32_t width, std::uint32_t height)
    {
        glfwSetErrorCallback(glfw_error_callback);

        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, GAMECOE_GRAPHICS_VERSION_MAJOR);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, GAMECOE_GRAPHICS_VERSION_MINOR);

#if GAMECOE_USE_OPENGL
        glfwWindowHint(GLFW_OPENGL_PROFILE, GAMECOE_GRAPHICS_PROFILE);
    #if defined(__APPLE__)
        glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
    #endif
        glfwWindowHint(GLFW_SAMPLES, 4);
#endif

        GLFWwindow *current = glfwGetCurrentContext();
        GLFWwindow *glfw_window = glfwCreateWindow(width, height, title.c_str(), nullptr, current);
        if (!glfw_window)
            return std::unexpected(internal::make_error(error_code::window_creation_failure,
                                                        "window::create(): Failed to create glfw window"));

        if (!current) // multi-window support
        {
            glfwMakeContextCurrent(glfw_window);
            glfwSwapInterval(0); // TODO: maybe in the future allow the users to limit their FPS
        }

        logcoe::info("window::create(): created window \"" + title + "\" (" + std::to_string(width) + "x" +
                     std::to_string(height) + ")");

        int fb_width, fb_height;
        glfwGetFramebufferSize(glfw_window, &fb_width, &fb_height);

        return window{ glfw_window, title, static_cast<std::uint32_t>(fb_width),
                       static_cast<std::uint32_t>(fb_height) };
    }

    bool window::active()
    {
        GAMECOE_ASSERT_GUARD(m_window, "window::active(): window is null", false);

        if (m_first_frame)
            m_first_frame = false;
        else
        {
#if GAMECOE_USE_OPENGL
            glfwSwapBuffers(m_window);
#endif
        }

        return !glfwWindowShouldClose(m_window);
    }

    void window::close()
    {
        GAMECOE_ASSERT_GUARD(m_window, "window::close(): window is null");

        glfwSetWindowShouldClose(m_window, GLFW_TRUE);
    }

    std::uint32_t window::width() const noexcept
    {
        return m_width;
    }

    std::uint32_t window::height() const noexcept
    {
        return m_height;
    }

    float window::aspect_ratio() const noexcept
    {
        return static_cast<float>(m_width) / static_cast<float>(m_height);
    }

} // namespace gamecoe
