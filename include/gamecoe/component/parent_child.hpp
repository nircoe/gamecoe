#pragma once

#include <gamecoe/entity/entity.hpp>
#include <type_traits>
#include <vector>

namespace gamecoe
{
    namespace components
    {
        struct parent
        {
            entity handle = entity::invalid();

            [[nodiscard]] bool has_parent() const { return handle != entity::invalid(); }
        };

        struct children
        {
            std::vector<entity> handles;

            [[nodiscard]] bool has_children() const { return !handles.empty(); }
        };

        static_assert(std::is_standard_layout_v<parent>);
        static_assert(std::is_trivially_copyable_v<parent>);
        static_assert(sizeof(parent) == 4);
    } // namespace components
} // namespace gamecoe
