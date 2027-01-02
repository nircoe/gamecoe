#pragma once

namespace gamecoe
{
    namespace internal
    {
        void update_delta_time();
        void reset_delta_time();
    } // namespace internal

    [[nodiscard]] float delta_time() noexcept;
} // namespace gamecoe
