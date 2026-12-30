#pragma once

#include <gamecoe/utils/frustum.hpp>
#include <gamecoe_config.hpp>
#include <glm/glm.hpp>
#include <cstdint>
#include <type_traits>

namespace gamecoe
{
    namespace components
    {
#if GAMECOE_HAS_UBO
        constexpr std::uint32_t CAMERA_UBO_BINDING_POINT = 0;
#endif

        // camera_system writes this every frame for an entity that has a camera. To use your own math, add only
        // camera_matrices and write it from your own system. A system that edits the engine's result, like a camera
        // shake, needs run_before("camera_system", "shake") or its changes are overwritten.
        // Identity until camera_system first computes it. In Release a camera that was never valid stays that way.
        struct camera_matrices
        {
            glm::mat4 view{ 1.0f };
            glm::mat4 projection{ 1.0f };
            glm::vec4 viewport{ 0.0f, 0.0f, 1.0f, 1.0f };

            [[nodiscard]] glm::mat4 view_projection() const noexcept { return projection * view; }

            // Call it once before the loop, not per entity.
            [[nodiscard]] gamecoe::frustum compute_frustum() const noexcept
            {
                // The view is applied to the planes, view_projection loses the far plane far from the origin.
                gamecoe::frustum result = gamecoe::frustum::from_matrix(projection);
                const glm::mat4 to_world = glm::transpose(view);
                for (glm::vec4 &plane : result.planes)
                {
                    plane = to_world * plane;
                    const float length = glm::length(glm::vec3(plane));
                    plane = length > 0.0f ? plane / length : glm::vec4(0.0f);
                }
                return result;
            }
        };

        static_assert(std::is_standard_layout_v<camera_matrices>);
        static_assert(std::is_trivially_copyable_v<camera_matrices>);
        static_assert(sizeof(camera_matrices) == 144);
    } // namespace components
} // namespace gamecoe
