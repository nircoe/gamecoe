#include <gamecoe/graphics/shape_batch.hpp>
#include <gamecoe/utils/error_handler.hpp>
#include <gamecoe/utils/geometry.hpp>
#include <gamecoe_config.hpp>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <utility>

#if GAMECOE_USE_OPENGL
    #include <glad/gl.h>
#endif

namespace gamecoe
{
    namespace internal
    {
        extern const char *const SHAPE_2D_VERT;
        extern const char *const SHAPE_2D_FRAG;
        extern const char *const SPHERE_VERT;
        extern const char *const SPHERE_FRAG;
    } // namespace internal

    namespace graphics
    {
        namespace
        {
            constexpr std::uint32_t MODEL_ROWS_LOCATION = 1;
            constexpr std::uint32_t COLOR_LOCATION = 4;
            constexpr std::uint32_t KIND_LOCATION = 5;

            static_assert(std::to_underlying(shape::triangle) == 1, "update TRIANGLE in shape_2d.vert");
            static_assert(std::to_underlying(shape::box) == 3, "update BOX in shape_2d.vert and shape_2d.frag");
            static_assert(std::to_underlying(shape::circle) == 4, "update CIRCLE in shape_2d.frag");

            struct camera_block
            {
                glm::mat4 projection;
                glm::mat4 view;
                glm::vec4 forward;
            };

            static_assert(sizeof(camera_block) == 144);

#if GAMECOE_USE_OPENGL
            enum class draw_group : std::uint8_t
            {
                shape_2d,
                box,
                sphere,
            };

            [[nodiscard]] draw_group group_of(std::uint32_t kind) noexcept
            {
                if (kind == std::to_underlying(shape::box)) return draw_group::box;
                if (kind == std::to_underlying(shape::sphere)) return draw_group::sphere;
                return draw_group::shape_2d;
            }

            [[nodiscard]] bool is_singular(const glm::mat3 &axes)
            {
                constexpr float EPSILON = 1e-6f;
                const float size = glm::length(axes[0]) * glm::length(axes[1]) * glm::length(axes[2]);
                return std::abs(glm::determinant(axes)) <= size * EPSILON;
            }
#endif
        } // namespace

        shape_batch::shape_batch(
            shader &&shape_2d, shader &&sphere, vertex_array &&cube, buffer &&instance_buffer, buffer &&camera_buffer)
            : m_shape_2d(std::move(shape_2d)), m_sphere(std::move(sphere)), m_cube(std::move(cube)),
              m_instance_buffer(std::move(instance_buffer)), m_camera_buffer(std::move(camera_buffer))
        {
        }

        std::expected<shape_batch, error> shape_batch::create()
        {
#if GAMECOE_USE_OPENGL
            internal::clear_error();

            auto shape_2d = shader::create_from_source(internal::SHAPE_2D_VERT, internal::SHAPE_2D_FRAG);
            if (!shape_2d) return std::unexpected(shape_2d.error());

            auto sphere = shader::create_from_source(internal::SPHERE_VERT, internal::SPHERE_FRAG);
            if (!sphere) return std::unexpected(sphere.error());

            auto cube = vertex_array::create(geometry::box::vertices_flat(), 3, geometry::box::indices());
            if (!cube) return std::unexpected(cube.error());

            auto instance_buffer = buffer::create_vertex_buffer();
            if (!instance_buffer) return std::unexpected(instance_buffer.error());

            auto camera_buffer = buffer::create_uniform_buffer(components::CAMERA_UBO_BINDING_POINT);
            if (!camera_buffer) return std::unexpected(camera_buffer.error());

            for (const std::uint32_t program : { shape_2d->id(), sphere->id() })
                glUniformBlockBinding(program, glGetUniformBlockIndex(program, "CameraMatrices"),
                                      components::CAMERA_UBO_BINDING_POINT);

            cube->bind();
            for (std::uint32_t location = MODEL_ROWS_LOCATION; location <= KIND_LOCATION; ++location)
            {
                glEnableVertexAttribArray(location);
                glVertexAttribDivisor(location, 1);
            }
            cube->unbind();

            auto setup = internal::check_error("shape_batch::create():");
            if (!setup) return std::unexpected(setup.error());

            return shape_batch{ std::move(*shape_2d), std::move(*sphere), std::move(*cube), std::move(*instance_buffer),
                                std::move(*camera_buffer) };
#else
            return std::unexpected(internal::make_error(error_code::unsupported_platform,
                                                        "shape_batch::create(): Only OpenGL supported at the moment"));
#endif
        }

        std::expected<void, error> shape_batch::draw([[maybe_unused]] std::span<const shape_instance> instances,
                                                     [[maybe_unused]] const components::camera_matrices &camera)
        {
#if GAMECOE_USE_OPENGL
            internal::clear_debug_error();

            const glm::mat4 camera_to_world = glm::inverse(camera.view);
            const glm::vec4 camera_position(glm::vec3(camera_to_world[3]), 0.0f);

            m_instances.clear();
            for (const shape_instance &instance : instances)
            {
                assert(instance.kind != shape::invalid && "shape_batch::draw(): instance has an invalid shape");
                const bool is_known = instance.kind >= shape::triangle && instance.kind <= shape::sphere;
                if (!is_known || instance.color.alpha() == 0) continue;
                if (instance.kind == shape::sphere && is_singular(glm::mat3(instance.model))) continue;

                glm::mat4 camera_relative = instance.model;
                camera_relative[3] -= camera_position;
                const glm::mat4 rows = glm::transpose(camera_relative);
                m_instances.push_back(
                    { { rows[0], rows[1], rows[2] }, std::to_underlying(instance.kind), instance.color });
            }
            if (m_instances.empty()) return {};

            const glm::vec3 forward = -glm::normalize(glm::vec3(camera_to_world[2]));
            const camera_block block{ .projection = camera.projection,
                                      .view = glm::mat4(glm::mat3(camera.view)),
                                      .forward = glm::vec4(forward, 0.0f) };
            auto camera_upload = m_camera_buffer.upload_data(&block, sizeof(block));
            if (!camera_upload) return camera_upload;

            auto instance_upload =
                m_instance_buffer.upload_data(m_instances.data(), m_instances.size() * sizeof(gpu_instance));
            if (!instance_upload) return instance_upload;

            glBindBufferBase(GL_UNIFORM_BUFFER, components::CAMERA_UBO_BINDING_POINT, m_camera_buffer.id());

            const auto attribute_offset = [](std::size_t bytes) { return reinterpret_cast<const void *>(bytes); };
            constexpr GLsizei STRIDE = sizeof(gpu_instance);

            m_cube.bind();
            glBindBuffer(GL_ARRAY_BUFFER, m_instance_buffer.id());
            for (std::size_t first = 0, last = 0; first < m_instances.size(); first = last)
            {
                const draw_group group = group_of(m_instances[first].kind);
                while (last < m_instances.size() && group_of(m_instances[last].kind) == group)
                    ++last;

                const std::size_t run_offset = first * sizeof(gpu_instance);
                for (std::uint32_t row = 0; row < 3; ++row)
                    glVertexAttribPointer(MODEL_ROWS_LOCATION + row, 4, GL_FLOAT, GL_FALSE, STRIDE,
                                          attribute_offset(run_offset + row * sizeof(glm::vec4)));
                glVertexAttribPointer(COLOR_LOCATION, 4, GL_UNSIGNED_BYTE, GL_TRUE, STRIDE,
                                      attribute_offset(run_offset + offsetof(gpu_instance, color)));
                glVertexAttribIPointer(KIND_LOCATION, 1, GL_UNSIGNED_INT, STRIDE,
                                       attribute_offset(run_offset + offsetof(gpu_instance, kind)));

                const std::size_t index_count =
                    group == draw_group::shape_2d ? geometry::rectangle::indices().size() : m_cube.index_count();
                (group == draw_group::sphere ? m_sphere : m_shape_2d).use();
                glDrawElementsInstanced(GL_TRIANGLES, static_cast<GLsizei>(index_count), GL_UNSIGNED_INT, nullptr,
                                        static_cast<GLsizei>(last - first));
            }
            m_cube.unbind();

            return internal::check_debug_error("shape_batch::draw():");
#else
            return std::unexpected(internal::make_error(error_code::unsupported_platform,
                                                        "shape_batch::draw(): Only OpenGL supported at the moment"));
#endif
        }
    } // namespace graphics
} // namespace gamecoe
