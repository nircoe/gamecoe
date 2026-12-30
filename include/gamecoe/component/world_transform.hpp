#pragma once

#include <gamecoe/component/transform.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_inverse.hpp>
#include <glm/gtc/quaternion.hpp>
#include <type_traits>

namespace gamecoe
{
    namespace internal
    {
        [[nodiscard]] inline glm::vec3 direction_or(glm::vec3 axis, glm::vec3 fallback) noexcept
        {
            const float length = glm::length(axis);
            return length > 0.0f ? axis / length : fallback;
        }
    } // namespace internal

    namespace components
    {
        // Only transform_system writes this. Systems that run before it see last frame's value, and a new child
        // holds its local matrix until it runs. An inactive entity keeps its old value until it's active again.
        struct world_transform
        {
            glm::mat4 model_matrix{ 1.0f };

            [[nodiscard]] glm::vec3 position() const noexcept { return glm::vec3(model_matrix[3]); }

            // Computed from the matrix on every call. Approximate when a parent is squashed on one axis and the
            // child is rotated.
            [[nodiscard]] glm::vec3 scale() const noexcept
            {
                glm::vec3 result(glm::length(glm::vec3(model_matrix[0])), glm::length(glm::vec3(model_matrix[1])),
                                 glm::length(glm::vec3(model_matrix[2])));
                // A flip on any axis reads back as a flip on x.
                if (glm::determinant(glm::mat3(model_matrix)) < 0.0f) result.x = -result.x;
                return result;
            }

            // Computed from the matrix on every call. Approximate when a parent is squashed on one axis and the
            // child is rotated. Identity when any scale axis is zero.
            [[nodiscard]] glm::quat rotation() const noexcept
            {
                const glm::vec3 s = scale();
                if (s.x == 0.0f || s.y == 0.0f || s.z == 0.0f) return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);

                const glm::mat3 basis{ glm::vec3(model_matrix[0]) / s.x, glm::vec3(model_matrix[1]) / s.y,
                                       glm::vec3(model_matrix[2]) / s.z };
                // A squashed parent leaves the columns not at right angles, so the result isn't unit length.
                return glm::normalize(glm::quat_cast(basis));
            }

            // A negative own scale.z turns this the other way, transform::forward() ignores scale.
            [[nodiscard]] glm::vec3 forward() const noexcept
            {
                return internal::direction_or(-glm::vec3(model_matrix[2]), { 0.0f, 0.0f, -1.0f });
            }
            [[nodiscard]] glm::vec3 right() const noexcept
            {
                return internal::direction_or(glm::vec3(model_matrix[0]), { 1.0f, 0.0f, 0.0f });
            }
            [[nodiscard]] glm::vec3 up() const noexcept
            {
                return internal::direction_or(glm::vec3(model_matrix[1]), { 0.0f, 1.0f, 0.0f });
            }

            // Identity when the matrix can't be inverted.
            [[nodiscard]] glm::mat4 inverse_model_matrix() const noexcept
            {
                if (!internal::is_invertible(glm::mat3(model_matrix))) return glm::mat4(1.0f);
                return glm::affineInverse(model_matrix);
            }
        };

        static_assert(std::is_standard_layout_v<world_transform>);
        static_assert(std::is_trivially_copyable_v<world_transform>);
        static_assert(sizeof(world_transform) == 64);
    } // namespace components
} // namespace gamecoe
