#pragma once

#include <gamecoe/core/scene_id.hpp>
#include <type_traits>

namespace gamecoe
{
    namespace components
    {
        struct scene_tag
        {
            scene_id id{};
        };

        static_assert(std::is_standard_layout_v<scene_tag>);
        static_assert(std::is_trivially_copyable_v<scene_tag>);
        static_assert(sizeof(scene_tag) == 2);
    } // namespace components
} // namespace gamecoe
