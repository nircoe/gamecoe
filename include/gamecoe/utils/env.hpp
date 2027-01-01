#pragma once

#include <optional>
#include <string>

namespace gamecoe
{
    namespace internal
    {
        // Returns std::nullopt when the variable is not set
        [[nodiscard]] std::optional<std::string> get_env(const std::string &name);
    } // namespace internal
} // namespace gamecoe
