#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/matrix_access.hpp>
#include <array>
#include <cstddef>

namespace gamecoe
{
    struct frustum
    {
        // xyz is a unit normal pointing inside, w is the distance. All zeros means everything is inside.
        std::array<glm::vec4, 6> planes{};

        [[nodiscard]] static frustum from_matrix(const glm::mat4 &view_projection) noexcept
        {
            const std::array<glm::vec4, 3> axes{ glm::row(view_projection, 0), glm::row(view_projection, 1),
                                                 glm::row(view_projection, 2) };
            const glm::vec4 w = glm::row(view_projection, 3);

            frustum result;
            for (std::size_t i = 0; i < axes.size(); ++i)
            {
                // An infinite far plane has no normal, dividing by its length would give NaN. The limit is
                // relative, a very large orthographic view has tiny but valid normals.
                const float limit = 1e-6f * (glm::length(glm::vec3(w)) + glm::length(glm::vec3(axes[i])));
                const glm::vec4 low = w + axes[i];
                const glm::vec4 high = w - axes[i];
                const float low_length = glm::length(glm::vec3(low));
                const float high_length = glm::length(glm::vec3(high));

                if (low_length > limit) result.planes[i * 2] = low / low_length;
                if (high_length > limit) result.planes[i * 2 + 1] = high / high_length;
            }
            return result;
        }

        // Can return true for a sphere just outside a corner, never false for a visible one.
        [[nodiscard]] bool intersects(glm::vec3 center, float radius) const noexcept
        {
            for (const glm::vec4 &plane : planes)
            {
                // A NaN fails this check, so the object stays visible.
                if (glm::dot(glm::vec3(plane), center) + plane.w < -radius) return false;
            }
            return true;
        }
    };
} // namespace gamecoe
