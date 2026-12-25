#include <gamecoe/utils/collision.hpp>
#include <gamecoe/utils/error_handler.hpp>
#include <gamecoe/utils/geometry.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <utility>

namespace gamecoe
{
    namespace collision
    {
        namespace internal
        {
            constexpr float TOLERANCE = 1e-4f;

            struct outline
            {
                std::size_t count = 0;
                std::array<glm::vec2, 4> points{};
            };

            struct range
            {
                float min = 0.0f;
                float max = 0.0f;
            };

            bool has_flat_area(const glm::mat4 &model)
            {
                const glm::vec3 x(model[0]);
                const glm::vec3 y(model[1]);
                const float x_length = glm::length(x);
                const float y_length = glm::length(y);

                if (!(std::abs(x.z) <= TOLERANCE * x_length) || !(std::abs(y.z) <= TOLERANCE * y_length)) return false;

                return std::abs(x.x * y.y - x.y * y.x) > TOLERANCE * x_length * y_length;
            }

            bool are_z_ranges_touching(const glm::mat4 &a_model, const glm::mat4 &b_model)
            {
                const float thickness = glm::length(glm::vec3(a_model[2])) + glm::length(glm::vec3(b_model[2]));
                return std::abs(a_model[3].z - b_model[3].z) <= thickness * 0.5f;
            }

            template <std::size_t N>
            outline make_outline(const std::array<glm::vec3, N> &vertices, const glm::mat4 &model)
            {
                const std::array<glm::vec3, N> transformed = geometry::transform_vertices(vertices, model);

                outline result{ .count = N };
                for (std::size_t i = 0; i < N; ++i)
                    result.points[i] = glm::vec2(transformed[i]);

                return result;
            }

            std::optional<outline> find_outline(shape type, const glm::mat4 &model)
            {
                switch (type)
                {
                    case shape::triangle:
                        return make_outline(geometry::triangle::vertices(), model);
                    case shape::rectangle:
                        return make_outline(geometry::rectangle::vertices(), model);
                    case shape::invalid:
                    case shape::box:
                    case shape::circle:
                    case shape::sphere:
                        return std::nullopt;
                }
                std::unreachable();
            }

            range project(const outline &polygon, glm::vec2 axis)
            {
                range result{ glm::dot(polygon.points[0], axis), glm::dot(polygon.points[0], axis) };
                for (std::size_t i = 1; i < polygon.count; ++i)
                {
                    const float point = glm::dot(polygon.points[i], axis);
                    result.min = std::min(result.min, point);
                    result.max = std::max(result.max, point);
                }

                return result;
            }

            std::optional<contact> find_outline_contact(const outline &a, const outline &b)
            {
                contact smallest{ .depth = std::numeric_limits<float>::infinity() };

                for (const outline *edges : { &a, &b })
                {
                    for (std::size_t i = 0; i < edges->count; ++i)
                    {
                        const glm::vec2 edge = edges->points[(i + 1) % edges->count] - edges->points[i];
                        const glm::vec2 axis = glm::vec2(-edge.y, edge.x) / glm::length(edge);

                        const range a_range = project(a, axis);
                        const range b_range = project(b, axis);
                        const float back = a_range.max - b_range.min;
                        const float forward = b_range.max - a_range.min;

                        if (!(back >= 0.0f) || !(forward >= 0.0f)) return std::nullopt;

                        if (back < smallest.depth) smallest = { glm::vec3(-axis, 0.0f), back };
                        if (forward < smallest.depth) smallest = { glm::vec3(axis, 0.0f), forward };
                    }
                }

                return smallest;
            }
        } // namespace internal

        std::optional<contact> find_contact(shape a, const glm::mat4 &a_model, shape b, const glm::mat4 &b_model)
        {
            GAMECOE_ASSERT_GUARD(a != shape::invalid && b != shape::invalid,
                                 "find_contact called with an invalid shape", std::nullopt);

            if (!internal::has_flat_area(a_model) || !internal::has_flat_area(b_model)) return std::nullopt;
            if (!internal::are_z_ranges_touching(a_model, b_model)) return std::nullopt;

            const std::optional<internal::outline> a_outline = internal::find_outline(a, a_model);
            const std::optional<internal::outline> b_outline = internal::find_outline(b, b_model);
            if (!a_outline || !b_outline) return std::nullopt;

            return internal::find_outline_contact(*a_outline, *b_outline);
        }
    } // namespace collision
} // namespace gamecoe
