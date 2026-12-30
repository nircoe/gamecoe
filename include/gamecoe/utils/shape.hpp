#pragma once

#include <cstdint>

namespace gamecoe
{
    enum class shape : std::uint8_t
    {
        invalid,
        triangle,
        rectangle,
        box,
        circle,
        sphere,
        // TODO: Support more primitive shapes
    };
} // namespace gamecoe
