#pragma once

#include <gamecoe_config.hpp>

// gamecoe headers
#include <gamecoe/core/input.hpp>
#include <gamecoe/core/time.hpp>
#include <gamecoe/entity/component_pool.hpp>
#include <gamecoe/entity/entity.hpp>
#include <gamecoe/entity/sparse_set.hpp>
#include <gamecoe/utils/colors.hpp>

// gamecoe toolkit libraries headers
#if GAMECOE_USE_LOGCOE
    #include <logcoe.hpp>
#endif
#if GAMECOE_USE_SOUNDCOE
    #include <soundcoe.hpp>
#endif
