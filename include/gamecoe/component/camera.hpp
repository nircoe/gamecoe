#pragma once

#include <glm/glm.hpp>
#include <cstdint>
#include <type_traits>

namespace gamecoe
{
    namespace components
    {
        enum class projection : std::uint8_t
        {
            perspective,
            orthographic
        };

        // Adding it also adds camera_matrices, and removing it removes them. Don't pass both to create_entity().
        struct camera
        {
            projection kind = projection::perspective;
            float fov = glm::radians(45.0f); // vertical, in radians, perspective only
            float size = 10.0f;              // full visible height, orthographic only
            float near_plane = 0.1f;
            float far_plane = 100.0f;
            glm::vec4 viewport{ 0.0f, 0.0f, 1.0f, 1.0f }; // x, y, width, height as fractions of the window
        };

        static_assert(std::is_standard_layout_v<camera>);
        static_assert(std::is_trivially_copyable_v<camera>);
        static_assert(sizeof(camera) == 36);
    } // namespace components
} // namespace gamecoe
