#include <gamecoe/component/camera.hpp>
#include <gamecoe/component/camera_matrices.hpp>
#include <gamecoe/component/world_transform.hpp>
#include <gamecoe/core/game.hpp>
#include <gamecoe/core/window.hpp>
#include <gamecoe/entity/entities.hpp>
#include <gamecoe/system/camera_system.hpp>
#include <gamecoe/utils/error_handler.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <cassert>
#include <cmath>

namespace
{
    // Every check is written so that NaN fails it.
    bool is_valid(const gamecoe::components::camera &cam)
    {
        const glm::vec4 &viewport = cam.viewport;
        if (!std::isfinite(viewport.x) || !std::isfinite(viewport.y) || !std::isfinite(viewport.z) ||
            !std::isfinite(viewport.w))
            return false;
        if (!(viewport.z >= 0.0f && viewport.w >= 0.0f)) return false;

        if (!std::isfinite(cam.near_plane) || !std::isfinite(cam.far_plane)) return false;
        if (!(cam.far_plane > cam.near_plane)) return false;

        if (cam.kind == gamecoe::components::projection::perspective)
            return cam.fov > 0.0f && cam.fov < glm::pi<float>() && cam.near_plane > 0.0f;

        return std::isfinite(cam.size) && cam.size > 0.0f;
    }
} // namespace

namespace gamecoe
{
    namespace systems
    {
        void camera_system(game &g)
        {
            const window *main_window = g.window();
            GAMECOE_ASSERT_GUARD(main_window, "systems::camera_system(): called on a moved-from game");

            const float window_aspect = main_window->aspect_ratio();

            for (auto [e, world, cam, matrices] :
                 g.entities()
                     .extract_with_frozen<const components::world_transform, const components::camera,
                                          components::camera_matrices>())
            {
                const bool valid = is_valid(cam);
                assert(valid && "systems::camera_system(): camera has invalid values");
                if (!valid) continue;

                if (cam.viewport.z == 0.0f || cam.viewport.w == 0.0f)
                {
                    matrices.viewport = cam.viewport;
                    continue;
                }

                const float aspect = window_aspect * cam.viewport.z / cam.viewport.w;
                if (!(std::isfinite(aspect) && aspect > 0.0f)) continue;

                const glm::vec3 position = world.position();
                if (!(std::isfinite(position.x) && std::isfinite(position.y) && std::isfinite(position.z))) continue;

                // A zero scale axis can leave forward and up parallel, lookAt would return NaN.
                const glm::vec3 forward = world.forward();
                const glm::vec3 up = world.up();
                const glm::vec3 side = glm::cross(forward, up);
                if (!(glm::dot(side, side) >= 1e-6f)) continue;

                // The position is applied after lookAt, far from the origin position + forward loses the direction.
                // Not the inverse model matrix, a parent flipped on x would mirror the screen. Here a flip on x
                // changes nothing, on y it turns the view upside down and on z it turns the view backwards.
                matrices.view = glm::translate(glm::lookAt(glm::vec3(0.0f), forward, up), -position);

                if (cam.kind == components::projection::perspective)
                    matrices.projection = glm::perspective(cam.fov, aspect, cam.near_plane, cam.far_plane);
                else
                {
                    const float half_height = cam.size * 0.5f;
                    const float half_width = half_height * aspect;
                    matrices.projection =
                        glm::ortho(-half_width, half_width, -half_height, half_height, cam.near_plane, cam.far_plane);
                }

                matrices.viewport = cam.viewport;
            }
        }
    } // namespace systems
} // namespace gamecoe
