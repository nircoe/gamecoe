#include <gamecoe/graphics/shape_batch.hpp>
#include <gamecoe/utils/error_handler.hpp>
#include <gamecoe/utils/geometry.hpp>
#include <gamecoe_config.hpp>
#include <cassert>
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
    } // namespace internal

    namespace graphics
    {
        namespace
        {
            constexpr std::uint32_t MODEL_ROWS_LOCATION = 1;
            constexpr std::uint32_t COLOR_LOCATION = 4;
            constexpr std::uint32_t KIND_LOCATION = 5;

            static_assert(std::to_underlying(shape::triangle) == 1, "update TRIANGLE in shape_2d.vert");
            static_assert(std::to_underlying(shape::circle) == 4, "update CIRCLE in shape_2d.frag");

            struct camera_block
            {
                glm::mat4 projection;
                glm::mat4 view;
                glm::vec4 position;
                glm::vec4 forward;
            };

            static_assert(sizeof(camera_block) == 160);
        } // namespace

        shape_batch::shape_batch(shader &&shape_2d,
                                 vertex_array &&quad,
                                 buffer &&instance_buffer,
                                 buffer &&camera_buffer)
            : m_shape_2d(std::move(shape_2d)), m_quad(std::move(quad)), m_instance_buffer(std::move(instance_buffer)),
              m_camera_buffer(std::move(camera_buffer))
        {
        }

        std::expected<shape_batch, error> shape_batch::create()
        {
#if GAMECOE_USE_OPENGL
            internal::clear_error();

            auto shape_2d = shader::create_from_source(internal::SHAPE_2D_VERT, internal::SHAPE_2D_FRAG);
            if (!shape_2d) return std::unexpected(shape_2d.error());

            auto quad = vertex_array::create(geometry::rectangle::vertices_flat(), 3, geometry::rectangle::indices());
            if (!quad) return std::unexpected(quad.error());

            auto instance_buffer = buffer::create_vertex_buffer();
            if (!instance_buffer) return std::unexpected(instance_buffer.error());

            auto camera_buffer = buffer::create_uniform_buffer(components::CAMERA_UBO_BINDING_POINT);
            if (!camera_buffer) return std::unexpected(camera_buffer.error());

            glUniformBlockBinding(shape_2d->id(), glGetUniformBlockIndex(shape_2d->id(), "CameraMatrices"),
                                  components::CAMERA_UBO_BINDING_POINT);

            const auto attribute_offset = [](std::size_t bytes) { return reinterpret_cast<const void *>(bytes); };
            constexpr GLsizei STRIDE = sizeof(gpu_instance);

            quad->bind();
            glBindBuffer(GL_ARRAY_BUFFER, instance_buffer->id());
            for (std::uint32_t row = 0; row < 3; ++row)
                glVertexAttribPointer(MODEL_ROWS_LOCATION + row, 4, GL_FLOAT, GL_FALSE, STRIDE,
                                      attribute_offset(row * sizeof(glm::vec4)));
            glVertexAttribPointer(COLOR_LOCATION, 4, GL_UNSIGNED_BYTE, GL_TRUE, STRIDE,
                                  attribute_offset(offsetof(gpu_instance, color)));
            glVertexAttribIPointer(KIND_LOCATION, 1, GL_UNSIGNED_INT, STRIDE,
                                   attribute_offset(offsetof(gpu_instance, kind)));
            for (std::uint32_t location = MODEL_ROWS_LOCATION; location <= KIND_LOCATION; ++location)
            {
                glEnableVertexAttribArray(location);
                glVertexAttribDivisor(location, 1);
            }
            quad->unbind();

            auto setup = internal::check_error("shape_batch::create():");
            if (!setup) return std::unexpected(setup.error());

            return shape_batch{ std::move(*shape_2d), std::move(*quad), std::move(*instance_buffer),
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

            m_instances.clear();
            for (const shape_instance &instance : instances)
            {
                assert(instance.kind != shape::invalid && "shape_batch::draw(): instance has an invalid shape");
                const bool is_2d = instance.kind == shape::triangle || instance.kind == shape::rectangle ||
                                   instance.kind == shape::circle;
                if (!is_2d || instance.color.alpha() == 0) continue;

                const glm::mat4 rows = glm::transpose(instance.model);
                m_instances.push_back(
                    { { rows[0], rows[1], rows[2] }, std::to_underlying(instance.kind), instance.color });
            }
            if (m_instances.empty()) return {};

            const glm::mat4 camera_to_world = glm::inverse(camera.view);
            const camera_block block{ .projection = camera.projection,
                                      .view = camera.view,
                                      .position = camera_to_world[3],
                                      .forward = -camera_to_world[2] };
            auto camera_upload = m_camera_buffer.upload_data(&block, sizeof(block));
            if (!camera_upload) return camera_upload;

            auto instance_upload =
                m_instance_buffer.upload_data(m_instances.data(), m_instances.size() * sizeof(gpu_instance));
            if (!instance_upload) return instance_upload;

            m_shape_2d.use();
            glBindBufferBase(GL_UNIFORM_BUFFER, components::CAMERA_UBO_BINDING_POINT, m_camera_buffer.id());

            m_quad.bind();
            glDrawElementsInstanced(GL_TRIANGLES, static_cast<GLsizei>(m_quad.index_count()), GL_UNSIGNED_INT, nullptr,
                                    static_cast<GLsizei>(m_instances.size()));
            m_quad.unbind();

            return internal::check_debug_error("shape_batch::draw():");
#else
            return std::unexpected(internal::make_error(error_code::unsupported_platform,
                                                        "shape_batch::draw(): Only OpenGL supported at the moment"));
#endif
        }
    } // namespace graphics
} // namespace gamecoe
