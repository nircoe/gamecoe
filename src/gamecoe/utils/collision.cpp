#include <gamecoe/utils/collision.hpp>
#include <gamecoe/utils/error_handler.hpp>
#include <gamecoe/utils/geometry.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <span>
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
                float radius = 0.0f;
                std::array<glm::vec2, 16> points{};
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

            outline make_circle_outline(const glm::mat4 &model)
            {
                const glm::vec2 x(model[0]);
                const glm::vec2 y(model[1]);
                const float x_length = glm::length(x);
                const float y_length = glm::length(y);

                const bool is_round = std::abs(x_length - y_length) <= TOLERANCE * x_length &&
                                      std::abs(glm::dot(x, y)) <= TOLERANCE * x_length * y_length;
                if (!is_round) return make_outline(geometry::circle::vertices(), model);

                return outline{ .count = 1, .radius = x_length * 0.5f, .points{ glm::vec2(model[3]) } };
            }

            std::optional<outline> find_outline(shape type, const glm::mat4 &model)
            {
                switch (type)
                {
                    case shape::triangle:
                        return make_outline(geometry::triangle::vertices(), model);
                    case shape::rectangle:
                        return make_outline(geometry::rectangle::vertices(), model);
                    case shape::circle:
                        return make_circle_outline(model);
                    case shape::invalid:
                    case shape::box:
                    case shape::sphere:
                        return std::nullopt;
                }
                GAMECOE_ASSERT_LOG(false, "find_contact called with an unknown shape");
                return std::nullopt;
            }

            range project(const outline &shape_outline, glm::vec2 axis)
            {
                range result{ glm::dot(shape_outline.points[0], axis), glm::dot(shape_outline.points[0], axis) };
                for (std::size_t i = 1; i < shape_outline.count; ++i)
                {
                    const float point = glm::dot(shape_outline.points[i], axis);
                    result.min = std::min(result.min, point);
                    result.max = std::max(result.max, point);
                }

                return { result.min - shape_outline.radius, result.max + shape_outline.radius };
            }

            glm::vec2 nearest_point(const outline &shape_outline, glm::vec2 from)
            {
                return std::ranges::min(std::span(shape_outline.points).first(shape_outline.count), {},
                                        [from](glm::vec2 point) { return glm::dot(point - from, point - from); });
            }

            std::optional<contact> find_outline_contact(const outline &a, const outline &b)
            {
                contact smallest{ .depth = std::numeric_limits<float>::infinity() };

                const auto test_axis = [&](glm::vec2 axis)
                {
                    const range a_range = project(a, axis);
                    const range b_range = project(b, axis);
                    const float back = a_range.max - b_range.min;
                    const float forward = b_range.max - a_range.min;

                    if (!(back >= 0.0f) || !(forward >= 0.0f)) return false;

                    if (back < smallest.depth) smallest = { glm::vec3(-axis, 0.0f), back };
                    if (forward < smallest.depth) smallest = { glm::vec3(axis, 0.0f), forward };
                    return true;
                };

                for (const outline *edges : { &a, &b })
                {
                    if (edges->count == 1) continue;

                    for (std::size_t i = 0; i < edges->count; ++i)
                    {
                        const glm::vec2 edge = edges->points[(i + 1) % edges->count] - edges->points[i];
                        if (!test_axis(glm::vec2(-edge.y, edge.x) / glm::length(edge))) return std::nullopt;
                    }
                }

                for (const auto &[round, other] : { std::pair{ &a, &b }, std::pair{ &b, &a } })
                {
                    if (round->count != 1) continue;

                    const glm::vec2 offset = nearest_point(*other, round->points[0]) - round->points[0];
                    const float length = glm::length(offset);
                    if (!std::isfinite(length)) return std::nullopt;

                    const glm::vec2 axis = length > 0.0f ? offset / length : glm::vec2(-1.0f, 0.0f);
                    if (!test_axis(axis)) return std::nullopt;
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

            // Far from the origin a thin shape's corners round to the same float, so build both around a
            const glm::vec4 origin(a_model[3].x, a_model[3].y, 0.0f, 0.0f);
            glm::mat4 a_local = a_model;
            glm::mat4 b_local = b_model;
            a_local[3] -= origin;
            b_local[3] -= origin;

            const std::optional<internal::outline> a_outline = internal::find_outline(a, a_local);
            const std::optional<internal::outline> b_outline = internal::find_outline(b, b_local);
            if (!a_outline || !b_outline) return std::nullopt;

            return internal::find_outline_contact(*a_outline, *b_outline);
        }
    } // namespace collision
} // namespace gamecoe
