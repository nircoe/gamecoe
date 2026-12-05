#pragma once

#include <gamecoe_config.hpp>
#include <cstdint>

// macros
#if GAMECOE_USE_VULKAN // Not supported yet!
    #define GAMECOE_VULKAN_API_VERSION                                                                                 \
        VK_MAKE_VERSION(GAMECOE_GRAPHICS_VERSION_MAJOR, GAMECOE_GRAPHICS_VERSION_MINOR, 0)
#endif

// constants
namespace constcoe
{
#if GAMECOE_HAS_UBO
    constexpr std::uint32_t CAMERA_UBO_BINDING_POINT = 0;
#endif
} // namespace constcoe
