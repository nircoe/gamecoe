#pragma once

#include <gamecoe/utils/shape.hpp>
#include <glm/glm.hpp>
#include <optional>

namespace gamecoe
{
    namespace collision
    {
        struct contact
        {
            glm::vec3 normal{}; // unit length, z is 0, the direction to push a out
            float depth = 0.0f; // 0 when the shapes only touch
        };

        // Returns how to push a out of b in x and y. Shapes can only touch when their z distance is at most
        // half the sum of their z scales. Touching counts, but it's an exact comparison, so rotated shapes
        // that only just touch may go either way. A stretched circle counts as a 16-sided polygon.
        // A shape tilted around x or y is as narrow as it looks from the front.
        // std::nullopt when they don't touch, and for box, sphere, shapes with no area (edge-on too)
        // and NaN values.
        [[nodiscard]] std::optional<contact> find_contact(shape a,
                                                          const glm::mat4 &a_model,
                                                          shape b,
                                                          const glm::mat4 &b_model);
    } // namespace collision
} // namespace gamecoe
