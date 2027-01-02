#pragma once

#include <cstdint>
#include <type_traits>

namespace gamecoe
{
    namespace components
    {
        struct collision_layer
        {
            static constexpr std::uint8_t COUNT = 32;

            std::uint8_t layer = 0; // 0 to 31, an entity without this component is on layer 0
        };

        static_assert(std::is_standard_layout_v<collision_layer>);
        static_assert(std::is_trivially_copyable_v<collision_layer>);
        static_assert(sizeof(collision_layer) == 1);
    } // namespace components
} // namespace gamecoe
