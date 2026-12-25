#pragma once

#include <gamecoe/utils/frustum.hpp>
#include <glm/glm.hpp>
#include <type_traits>

namespace gamecoe
{
    namespace components
    {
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
                return gamecoe::frustum::from_matrix(view_projection());
            }
        };

        static_assert(std::is_standard_layout_v<camera_matrices>);
    } // namespace components
} // namespace gamecoe
