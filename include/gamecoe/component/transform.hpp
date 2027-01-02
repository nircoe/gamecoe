#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <cmath>
#include <type_traits>

namespace gamecoe
{
    namespace internal
    {
        // The limit is relative to the column lengths, so a very small but valid scale still passes.
        [[nodiscard]] inline bool is_invertible(const glm::mat3 &m) noexcept
        {
            const float lengths = glm::length(m[0]) * glm::length(m[1]) * glm::length(m[2]);
            return std::abs(glm::determinant(m)) > 1e-6f * lengths;
        }
    } // namespace internal

    namespace components
    {
        struct transform
        {
            glm::vec3 position{ 0.0f };
            glm::quat rotation{ 1.0f, 0.0f, 0.0f, 0.0f };
            glm::vec3 scale{ 1.0f };

            [[nodiscard]] glm::mat4 translation_matrix() const noexcept
            {
                return glm::translate(glm::mat4(1.0f), position);
            }
            [[nodiscard]] glm::mat4 rotation_matrix() const noexcept { return glm::mat4_cast(rotation); }
            [[nodiscard]] glm::mat4 scale_matrix() const noexcept { return glm::scale(glm::mat4(1.0f), scale); }
            // Built by hand to skip two mat4 multiplications, this runs per entity per frame.
            [[nodiscard]] glm::mat4 local_matrix() const noexcept
            {
                glm::mat4 m = glm::mat4_cast(rotation);
                m[0] *= scale.x;
                m[1] *= scale.y;
                m[2] *= scale.z;
                m[3] = glm::vec4(position, 1.0f);
                return m;
            }

            [[nodiscard]] glm::vec3 forward() const noexcept
            {
                return glm::normalize(rotation * glm::vec3(0.0f, 0.0f, -1.0f));
            }
            [[nodiscard]] glm::vec3 right() const noexcept
            {
                return glm::normalize(rotation * glm::vec3(1.0f, 0.0f, 0.0f));
            }
            [[nodiscard]] glm::vec3 up() const noexcept
            {
                return glm::normalize(rotation * glm::vec3(0.0f, 1.0f, 0.0f));
            }

            [[nodiscard]] glm::vec3 euler_rotation() const noexcept { return glm::eulerAngles(rotation); }

            void translate(glm::vec3 offset) { position += offset; }
            void rotate(glm::vec3 euler_offset) { rotation = glm::quat(euler_offset) * rotation; }
            void rotate_around(glm::vec3 axis, float angle)
            {
                rotation = rotation * glm::angleAxis(angle, glm::normalize(axis));
            }

            // target and world_up are in world space. A child entity must pass its parent's model_matrix,
            // the default is only right without a parent.
            // A negative own scale.z turns the world forward the other way.
            void look_at(glm::vec3 target,
                         glm::vec3 world_up = { 0.0f, 1.0f, 0.0f },
                         const glm::mat4 &parent_model = glm::mat4(1.0f))
            {
                const glm::mat3 parent_basis(parent_model);
                if (!internal::is_invertible(parent_basis)) return;

                const glm::vec3 to_target = target - glm::vec3(parent_model * glm::vec4(position, 1.0f));
                if (glm::dot(to_target, to_target) < 1e-12f) return;

                const glm::mat3 to_parent = glm::inverse(parent_basis);
                const glm::vec3 direction = glm::normalize(to_parent * to_target);

                // quatLookAt breaks when up is (almost) parallel to the direction. This is checked in world space,
                // a stretched parent can squeeze two different vectors together.
                const glm::vec3 world_side = glm::cross(glm::normalize(to_target), world_up);
                glm::vec3 up_hint;
                if (glm::dot(world_side, world_side) > 1e-4f * glm::dot(world_up, world_up))
                {
                    // The transpose takes the side vector to parent space and keeps it at a right angle to
                    // direction. A flipped parent turns it around.
                    glm::vec3 side = glm::transpose(parent_basis) * world_side;
                    if (glm::determinant(parent_basis) < 0.0f) side = -side;
                    up_hint = glm::normalize(glm::cross(side, direction));
                }
                else
                {
                    const glm::vec3 a = glm::abs(direction);
                    if (a.x <= a.y && a.x <= a.z)
                        up_hint = { 1.0f, 0.0f, 0.0f };
                    else if (a.y <= a.z)
                        up_hint = { 0.0f, 1.0f, 0.0f };
                    else
                        up_hint = { 0.0f, 0.0f, 1.0f };
                }

                rotation = glm::quatLookAt(direction, up_hint);
            }
        };

        static_assert(std::is_standard_layout_v<transform>);
        static_assert(std::is_trivially_copyable_v<transform>);
        static_assert(sizeof(transform) == 40);
    } // namespace components
} // namespace gamecoe
