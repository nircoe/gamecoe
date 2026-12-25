#pragma once

namespace gamecoe
{
    class game;

    namespace systems
    {
        // Writes camera_matrices for every active entity with a camera. Frozen scenes are included.
        // An invalid camera asserts in Debug and keeps its last matrices in Release.
        void camera_system(game &g);
    } // namespace systems
} // namespace gamecoe
