#pragma once

#include <gamecoe/component/camera_matrices.hpp>
#include <gamecoe/graphics/buffer.hpp>
#include <gamecoe/graphics/shader.hpp>
#include <gamecoe/graphics/vertex_array.hpp>
#include <gamecoe/utils/colors.hpp>
#include <gamecoe/utils/error.hpp>
#include <gamecoe/utils/shape.hpp>
#include <glm/glm.hpp>
#include <array>
#include <cstdint>
#include <expected>
#include <span>
#include <type_traits>
#include <vector>

namespace gamecoe
{
    namespace graphics
    {
        struct shape_instance
        {
            glm::mat4 model;
            gamecoe::color color;
            gamecoe::shape kind;
        };

        class shape_batch
        {
            struct gpu_instance
            {
                std::array<glm::vec4, 3> model_rows;
                std::uint32_t kind;
                gamecoe::color color;
            };

            static_assert(std::is_standard_layout_v<gpu_instance>);
            static_assert(std::is_trivially_copyable_v<gpu_instance>);
            static_assert(sizeof(gpu_instance) == 56);

            std::vector<gpu_instance> m_instances;
            shader m_shape_2d;
            shader m_sphere;
            vertex_array m_cube;
            buffer m_instance_buffer;
            buffer m_camera_buffer;

            shape_batch(shader &&shape_2d,
                        shader &&sphere,
                        vertex_array &&cube,
                        buffer &&instance_buffer,
                        buffer &&camera_buffer);

        public:
            [[nodiscard]] static std::expected<shape_batch, error> create();

            // Draws in list order. You set the depth, blend and viewport state, draw() doesn't touch it.
            // With depth writes off, a later shape always covers an earlier one. With depth writes on, a nearer
            // shape hides a later one behind it, and shapes at the same depth keep list order only with GL_LEQUAL.
            // See-through colors and smooth circle edges need blending with GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA.
            // Keep face culling off, spheres are drawn with their back faces, and keep glFrontFace at GL_CCW.
            // It changes the current shader program, the bound vertex array and uniform binding point 0 (create()
            // takes that point too), so set yours again after it.
            [[nodiscard]] std::expected<void, error> draw(std::span<const shape_instance> instances,
                                                          const components::camera_matrices &camera);
        };
    } // namespace graphics
} // namespace gamecoe
