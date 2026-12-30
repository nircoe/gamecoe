#pragma once

#include <gamecoe/entity/entity.hpp>
#include <glm/glm.hpp>
#include <type_traits>

namespace gamecoe
{
    class game;

    namespace collision
    {
        // What a collision callback gets. In on_end, normal and depth are zero and other can already be dead.
        struct hit
        {
            entity self = entity::invalid();
            entity other = entity::invalid();
            glm::vec3 normal{}; // unit length, z is 0, the direction to push self out
            float depth = 0.0f; // 0 when the shapes only touch
        };
    } // namespace collision

    namespace components
    {
        using collision_callback = void (*)(game &g, const collision::hit &hit);

        // Called once per frame after all contacts are found: every on_end, then on_begin, then on_continuous.
        // The first frame of a contact calls only on_begin. A callback can create, destroy and change anything.
        // When both entities have callbacks, each gets its own call.
        struct collision_callbacks
        {
            collision_callback on_begin = nullptr;
            collision_callback on_continuous = nullptr;
            collision_callback on_end = nullptr;
        };

        static_assert(std::is_standard_layout_v<collision_callbacks>);
        static_assert(std::is_trivially_copyable_v<collision_callbacks>);
        static_assert(sizeof(collision_callbacks) == 3 * sizeof(collision_callback));
    } // namespace components
} // namespace gamecoe
