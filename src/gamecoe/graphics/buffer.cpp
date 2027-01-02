#include <gamecoe/graphics/buffer.hpp>
#include <gamecoe/utils/error_handler.hpp>
#include <gamecoe_config.hpp>
#include <algorithm>

#if GAMECOE_USE_OPENGL
    #include <glad/gl.h>
#endif

namespace gamecoe
{
    namespace graphics
    {
        buffer::buffer(std::uint32_t id, std::uint32_t target) : m_allocated_size(0), m_id(id), m_target(target) { }

        buffer::buffer(buffer &&other) noexcept
            : m_allocated_size(other.m_allocated_size), m_id(other.m_id), m_target(other.m_target)
        {
            other.reset();
        }

        buffer &buffer::operator=(buffer &&other) noexcept
        {
            if (this == &other) return *this;

            destroy();

            m_allocated_size = other.m_allocated_size;
            m_id = other.m_id;
            m_target = other.m_target;

            other.reset();

            return *this;
        }

        void buffer::destroy()
        {
#if GAMECOE_USE_OPENGL
            if (m_id != 0) glDeleteBuffers(1, &m_id);
#endif
        }

        void buffer::reset() noexcept
        {
            m_allocated_size = 0;
            m_id = 0;
            m_target = 0;
        }

        buffer::~buffer()
        {
            destroy();
        }

        std::expected<buffer, error> buffer::create([[maybe_unused]] std::uint32_t target,
                                                    [[maybe_unused]] std::uint32_t binding_point)
        {
#if GAMECOE_USE_OPENGL
            std::uint32_t id = 0;
    #if GAMECOE_HAS_DSA
            glCreateBuffers(1, &id);
    #else
            glGenBuffers(1, &id);
    #endif
            if (id == 0)
                return std::unexpected(internal::make_error(error_code::resource_creation_failure,
                                                            "buffer::create(): Could not generate buffer"));

            if (target != GL_UNIFORM_BUFFER) return buffer{ id, target };

            internal::clear_error();
            glBindBufferBase(target, binding_point, id);
            auto result = internal::check_error("buffer::create(): Uniform Buffer:");
            if (!result)
            {
                glDeleteBuffers(1, &id);
                return std::unexpected(result.error());
            }

            return buffer{ id, target };
#else
            return std::unexpected(internal::make_error(error_code::unsupported_platform,
                                                        "buffer::create(): Only OpenGL supported at the moment"));
#endif
        }

        void buffer::bind() const
        {
#if GAMECOE_USE_OPENGL && !GAMECOE_HAS_DSA
            glBindBuffer(m_target, m_id);
#endif
        }

        void buffer::unbind() const
        {
#if GAMECOE_USE_OPENGL && !GAMECOE_HAS_DSA
            glBindBuffer(m_target, 0);
#endif
        }

        std::expected<void, error> buffer::upload_data([[maybe_unused]] const void *data,
                                                       [[maybe_unused]] std::size_t size)
        {
#if GAMECOE_USE_OPENGL
            if (size > m_allocated_size)
            {
                // At least double, so a size that grows every frame doesn't reallocate every frame.
                const std::size_t new_size = std::max(size, m_allocated_size * 2);
                std::uint32_t usage = (m_target == GL_UNIFORM_BUFFER) ? GL_DYNAMIC_DRAW : GL_STATIC_DRAW;
                internal::clear_error();
    #if GAMECOE_HAS_DSA
                glNamedBufferData(m_id, new_size, nullptr, usage);
    #else
                bind();
                glBufferData(m_target, new_size, nullptr, usage);
    #endif
                auto result = internal::check_error("buffer::upload_data():");
                if (!result) return result;
                m_allocated_size = new_size;
            }

            internal::clear_debug_error();
    #if GAMECOE_HAS_DSA
            glNamedBufferSubData(m_id, 0, size, data);
    #else
            bind();
            glBufferSubData(m_target, 0, size, data);
    #endif
            return internal::check_debug_error("buffer::upload_data():");
#else
            return std::unexpected(internal::make_error(error_code::unsupported_platform,
                                                        "buffer::upload_data(): Only OpenGL supported at the moment"));
#endif
        }

        std::uint32_t buffer::id() const noexcept
        {
            return m_id;
        }

        std::uint32_t buffer::target() const noexcept
        {
            return m_target;
        }

        std::expected<buffer, error> buffer::create_vertex_buffer()
        {
            return create(GL_ARRAY_BUFFER);
        }

        std::expected<buffer, error> buffer::create_index_buffer()
        {
            return create(GL_ELEMENT_ARRAY_BUFFER);
        }

        std::expected<buffer, error> buffer::create_uniform_buffer(std::uint32_t binding_point)
        {
            return create(GL_UNIFORM_BUFFER, binding_point);
        }
    } // namespace graphics
} // namespace gamecoe
