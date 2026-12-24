#pragma once

namespace gamecoe
{
    class game;

    namespace systems
    {
        // Writes every active entity's world_transform, parents before children. Frozen scenes are included.
        void transform_system(game &g);
    } // namespace systems
} // namespace gamecoe
