#pragma once

#include <gamecoe/entity/entity.hpp>
#include <array>

namespace gamecoe
{
    class game;

    namespace internal
    {
        // Two entities in contact, the smaller handle first. A side is open from its on_begin to its on_end.
        struct contact_pair
        {
            std::array<entity, 2> sides;
            std::array<bool, 2> open{};
        };
    } // namespace internal

    namespace systems
    {
        // Finds the 2D shapes that touch and calls their collision_callbacks. Entities in a frozen scene are left
        // out, and their contacts go on after the unfreeze.
        void collision_system(game &g);
    } // namespace systems
} // namespace gamecoe
