#include <gamecoe/component/camera.hpp>
#include <gamecoe/component/camera_matrices.hpp>
#include <gamecoe/component/parent_child.hpp>
#include <gamecoe/component/transform.hpp>
#include <gamecoe/component/world_transform.hpp>
#include <gamecoe/core/game.hpp>
#include <gamecoe/core/window.hpp>
#include <gamecoe/entity/command_buffer.hpp>
#include <gamecoe/entity/entities.hpp>
#include <gamecoe/entity/entity.hpp>
#include <gamecoe/system/camera_system.hpp>
#include <gamecoe/system/transform_system.hpp>
#include <support/scene_id.hpp>
#include <support/test_utils.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <gtest/gtest.h>
#include <array>
#include <cmath>
#include <limits>
#include <optional>
#include <utility>

using namespace gamecoe;
using namespace test_utils;

namespace
{
    components::transform at(float x, float y = 0.0f, float z = 0.0f)
    {
        components::transform t;
        t.position = glm::vec3(x, y, z);
        return t;
    }

    components::transform scaled(glm::vec3 scale)
    {
        components::transform t;
        t.scale = scale;
        return t;
    }

    components::transform rotated_at(glm::vec3 position, float degrees, glm::vec3 axis)
    {
        components::transform t;
        t.position = position;
        t.rotation = glm::angleAxis(glm::radians(degrees), glm::normalize(axis));
        return t;
    }

    components::camera orthographic(float size)
    {
        components::camera cam;
        cam.kind = components::projection::orthographic;
        cam.size = size;
        return cam;
    }

    components::camera with_viewport(glm::vec4 viewport)
    {
        components::camera cam;
        cam.viewport = viewport;
        return cam;
    }

    std::array<components::camera, 13> invalid_cameras()
    {
        const float nan = std::numeric_limits<float>::quiet_NaN();
        const float infinity = std::numeric_limits<float>::infinity();

        std::array<components::camera, 13> cams;
        cams[0].fov = nan;
        cams[1].fov = 0.0f;
        cams[2].fov = glm::pi<float>();
        cams[3].near_plane = nan;
        cams[4].near_plane = 0.0f;
        cams[5].far_plane = infinity;
        cams[6].far_plane = 0.05f;
        cams[7].viewport.x = nan;
        cams[8].viewport.z = -1.0f;
        cams[9].viewport.w = -1.0f;
        cams[10] = orthographic(0.0f);
        cams[11] = orthographic(nan);
        cams[12] = orthographic(infinity);
        return cams;
    }

    void expect_vec4_near(const glm::vec4 &actual, const glm::vec4 &expected, float epsilon = 1e-5f)
    {
        EXPECT_NEAR(actual.x, expected.x, epsilon);
        EXPECT_NEAR(actual.y, expected.y, epsilon);
        EXPECT_NEAR(actual.z, expected.z, epsilon);
        EXPECT_NEAR(actual.w, expected.w, epsilon);
    }

    void expect_matrices_near(const components::camera_matrices &actual, const components::camera_matrices &expected)
    {
        expect_mat4_near(actual.view, expected.view);
        expect_mat4_near(actual.projection, expected.projection);
        expect_vec4_near(actual.viewport, expected.viewport);
    }

    void expect_finite(const glm::mat4 &m)
    {
        for (int col = 0; col < 4; ++col)
            for (int row = 0; row < 4; ++row)
                EXPECT_TRUE(std::isfinite(m[col][row]));
    }

    glm::vec3 to_view(const components::camera_matrices &matrices, glm::vec3 point)
    {
        return glm::vec3(matrices.view * glm::vec4(point, 1.0f));
    }

    void build_empty_scene(command_buffer &) { }
} // namespace

//==============================================================================
//             CameraSystemTests - camera matrices system tests
//==============================================================================

class CameraSystemTests : public ::testing::Test
{
protected:
    std::optional<game> g;

    void SetUp() override
    {
        init_headless_gl();
        auto result = game::create(::testing::UnitTest::GetInstance()->current_test_info()->name());
        SKIP_IF_NOT(result.has_value(), "game::create() failed - no display/GL context available");
        g.emplace(std::move(*result));
    }

    void update()
    {
        systems::transform_system(*g);
        systems::camera_system(*g);
    }

    entity spawn(const components::transform &t, const components::camera &cam = components::camera{})
    {
        entity e = g->entities().create(t);
        g->entities().add_component<components::camera>(e, cam);
        return e;
    }

    entity spawn_child(const components::transform &parent, const components::transform &t)
    {
        entity e = spawn(t);
        g->entities().set_parent(e, g->entities().create(parent));
        return e;
    }

    components::transform &local(entity e) { return *g->entities().transform(e); }

    components::camera &cam(entity e) { return *g->entities().get_component<components::camera>(e); }

    components::camera_matrices matrices(entity e)
    {
        return *g->entities().get_component<components::camera_matrices>(e);
    }

    float window_aspect() const { return g->window()->aspect_ratio(); }
};

//==============================================================================
//                        View
//==============================================================================

TEST_F(CameraSystemTests, View)
{
    // Test 1: moved camera
    {
        entity e = spawn(at(1.0f, 2.0f, 3.0f));
        update();

        expect_mat4_near(matrices(e).view, glm::translate(glm::mat4(1.0f), glm::vec3(-1.0f, -2.0f, -3.0f)));
    }

    // Test 2: rotated camera, 90 degrees around y looks down -x
    {
        entity e = spawn(rotated_at({ 1.0f, 2.0f, 3.0f }, 90.0f, { 0.0f, 1.0f, 0.0f }));
        update();

        expect_vec3_near(to_view(matrices(e), { 1.0f, 2.0f, 3.0f }), glm::vec3(0.0f));
        expect_vec3_near(to_view(matrices(e), { -4.0f, 2.0f, 3.0f }), { 0.0f, 0.0f, -5.0f });
        expect_vec3_near(to_view(matrices(e), { 1.0f, 3.0f, 3.0f }), { 0.0f, 1.0f, 0.0f });
    }

    // Test 3: camera as a child uses the world position and rotation
    {
        entity e = spawn_child(rotated_at({ 10.0f, 0.0f, 0.0f }, 90.0f, { 0.0f, 1.0f, 0.0f }), at(0.0f, 0.0f, 5.0f));
        update();

        // The local +z offset turns into +x.
        expect_vec3_near(to_view(matrices(e), { 15.0f, 0.0f, 0.0f }), glm::vec3(0.0f));
        expect_vec3_near(to_view(matrices(e), { 10.0f, 0.0f, 0.0f }), { 0.0f, 0.0f, -5.0f });
    }
}

TEST_F(CameraSystemTests, ViewFarFromTheOrigin)
{
    const glm::vec3 far_position(1e6f);
    entity near_camera = spawn(rotated_at(glm::vec3(0.0f), 20.0f, { 1.0f, 2.0f, 0.0f }));
    entity far_camera = spawn(rotated_at(far_position, 20.0f, { 1.0f, 2.0f, 0.0f }));
    update();

    const glm::mat4 expected = matrices(near_camera).view;
    const components::world_transform world = *g->entities().get_component<components::world_transform>(far_camera);
    const glm::mat4 wrong = glm::lookAt(far_position, far_position + world.forward(), world.up());
    EXPECT_GT(glm::length(glm::vec3(wrong[2] - expected[2])), 1e-3f);

    for (int col = 0; col < 3; ++col)
        expect_vec4_near(matrices(far_camera).view[col], expected[col]);
}

//==============================================================================
//                        Parent Scale
//==============================================================================

TEST_F(CameraSystemTests, ParentScale)
{
    // Test 1: a parent scaled by 2 moves the camera but doesn't scale the view
    {
        entity e = spawn_child(scaled(glm::vec3(2.0f)), at(1.0f));
        update();

        expect_mat4_near(matrices(e).view, glm::translate(glm::mat4(1.0f), glm::vec3(-2.0f, 0.0f, 0.0f)));
    }

    // Test 2: a flip on x changes nothing, the inverse model matrix would mirror the screen
    {
        entity e = spawn_child(scaled({ -1.0f, 1.0f, 1.0f }), at(0.0f));
        update();

        const components::world_transform world = *g->entities().get_component<components::world_transform>(e);
        const glm::mat4 wrong = world.inverse_model_matrix();
        EXPECT_NEAR(wrong[0][0], -1.0f, 1e-5f);

        expect_mat4_near(matrices(e).view, glm::mat4(1.0f));
    }

    // Test 3: a flip on y turns the view upside down
    {
        entity e = spawn_child(scaled({ 1.0f, -1.0f, 1.0f }), at(0.0f));
        update();

        expect_vec3_near(to_view(matrices(e), { 1.0f, 2.0f, -3.0f }), { -1.0f, -2.0f, -3.0f });
    }

    // Test 4: a flip on z turns the view backwards
    {
        entity e = spawn_child(scaled({ 1.0f, 1.0f, -1.0f }), at(0.0f));
        update();

        expect_vec3_near(to_view(matrices(e), { 1.0f, 2.0f, 3.0f }), { -1.0f, 2.0f, -3.0f });
    }
}

TEST_F(CameraSystemTests, ZeroScale)
{
    // Test 1: one zero axis with a pitch leaves forward and up parallel, the last matrices stay
    {
        entity e = spawn_child(at(0.0f), rotated_at({ 1.0f, 2.0f, 3.0f }, 30.0f, { 1.0f, 0.0f, 0.0f }));
        update();
        const components::camera_matrices last = matrices(e);

        local(g->entities().get_component<components::parent>(e)->handle).scale.z = 0.0f;
        local(e).position.x = 5.0f;
        update();

        expect_matrices_near(matrices(e), last);
    }

    // Test 2: a fully zero scale gives finite matrices and still moves
    {
        entity e = spawn(at(1.0f, 2.0f, 3.0f));
        local(e).scale = glm::vec3(0.0f);
        update();

        expect_finite(matrices(e).view);
        expect_finite(matrices(e).projection);
        expect_vec3_near(to_view(matrices(e), { 1.0f, 2.0f, 3.0f }), glm::vec3(0.0f));
    }
}

//==============================================================================
//                        Projection and Viewport
//==============================================================================

TEST_F(CameraSystemTests, Projection)
{
    // Test 1: three cameras in one run, each with its own values
    {
        components::camera wide;
        wide.fov = glm::radians(90.0f);
        wide.near_plane = 1.0f;
        wide.far_plane = 50.0f;

        entity a = spawn(at(1.0f));
        entity b = spawn(at(2.0f), wide);
        entity c = spawn(at(3.0f), orthographic(20.0f));
        update();

        const float aspect = window_aspect();
        expect_mat4_near(matrices(a).projection, glm::perspective(glm::radians(45.0f), aspect, 0.1f, 100.0f));
        expect_mat4_near(matrices(b).projection, glm::perspective(glm::radians(90.0f), aspect, 1.0f, 50.0f));
        expect_mat4_near(matrices(c).projection,
                         glm::ortho(-10.0f * aspect, 10.0f * aspect, -10.0f, 10.0f, 0.1f, 100.0f));
        EXPECT_NEAR(matrices(a).view[3].x, -1.0f, 1e-5f);
        EXPECT_NEAR(matrices(b).view[3].x, -2.0f, 1e-5f);
        EXPECT_NEAR(matrices(c).view[3].x, -3.0f, 1e-5f);
    }

    // Test 2: size is the full visible height
    {
        entity e = spawn(at(0.0f), orthographic(10.0f));
        update();

        const glm::vec4 top = matrices(e).view_projection() * glm::vec4(0.0f, 5.0f, -1.0f, 1.0f);
        EXPECT_NEAR(top.y, 1.0f, 1e-5f);
    }

    // Test 3: a half-width viewport halves the aspect and is copied
    {
        const glm::vec4 right_half(0.5f, 0.0f, 0.5f, 1.0f);
        entity e = spawn(at(0.0f), with_viewport(right_half));
        update();

        expect_mat4_near(matrices(e).projection,
                         glm::perspective(glm::radians(45.0f), window_aspect() * 0.5f, 0.1f, 100.0f));
        expect_vec4_near(matrices(e).viewport, right_half);
    }

    // Test 4: a negative near plane is valid in orthographic, it shows what is behind the camera
    {
        components::camera behind = orthographic(10.0f);
        behind.near_plane = -10.0f;
        behind.far_plane = 10.0f;
        entity e = spawn(at(0.0f), behind);
        update();

        EXPECT_TRUE(matrices(e).compute_frustum().intersects({ 0.0f, 0.0f, 5.0f }, 0.0f));
        EXPECT_FALSE(matrices(e).compute_frustum().intersects({ 0.0f, 0.0f, 11.0f }, 0.0f));
    }
}

TEST_F(CameraSystemTests, ZeroSizeViewport)
{
    entity zero_width = spawn(at(1.0f));
    entity zero_height = spawn(at(1.0f));
    entity after = spawn(at(1.0f));
    update();
    const components::camera_matrices last = matrices(zero_width);

    const glm::vec4 no_width(0.5f, 0.0f, 0.0f, 1.0f);
    const glm::vec4 no_height(0.0f, 0.5f, 1.0f, 0.0f);
    cam(zero_width).viewport = no_width;
    cam(zero_height).viewport = no_height;
    for (entity e : { zero_width, zero_height, after })
        local(e).position.x = 5.0f;
    update();

    // Test 1: old matrices, new viewport
    {
        expect_matrices_near(matrices(zero_width), { last.view, last.projection, no_width });
        expect_matrices_near(matrices(zero_height), { last.view, last.projection, no_height });
    }

    // Test 2: the camera after them is still updated
    {
        EXPECT_NEAR(matrices(after).view[3].x, -5.0f, 1e-5f);
    }
}

//==============================================================================
//                        Which Entities Are Updated
//==============================================================================

TEST_F(CameraSystemTests, FrozenSceneIsUpdated)
{
    constexpr scene_id SCENE = scene_id::test_scene1;
    g->create_scene(SCENE, build_empty_scene);
    g->load_scene(SCENE);
    g->activate_scene(SCENE);
    test_prepare_to_play(*g);

    entity e = g->create_entity(SCENE, at(1.0f), components::camera{});
    g->freeze_scene(SCENE);
    ASSERT_TRUE(g->entities().is_frozen(e));

    local(e).position.x = 5.0f;
    update();

    EXPECT_NEAR(matrices(e).view[3].x, -5.0f, 1e-5f);
}

TEST_F(CameraSystemTests, SkippedEntities)
{
    // Test 1: an inactive camera keeps its old matrices until it is active again
    {
        entity e = spawn(at(1.0f));
        update();
        const components::camera_matrices last = matrices(e);

        g->entities().deactivate(e);
        local(e).position.x = 5.0f;
        cam(e).fov = 1.0f;
        update();
        expect_matrices_near(matrices(e), last);

        g->entities().activate(e);
        update();
        EXPECT_NEAR(matrices(e).view[3].x, -5.0f, 1e-5f);
    }

    // Test 2: a camera whose camera_matrices was removed gets none back
    {
        entity e = spawn(at(1.0f));
        entity after = spawn(at(2.0f));
        g->entities().remove_component<components::camera_matrices>(e);
        update();

        EXPECT_TRUE(g->entities().has_component<components::camera>(e));
        EXPECT_FALSE(g->entities().has_component<components::camera_matrices>(e));
        EXPECT_NEAR(matrices(after).view[3].x, -2.0f, 1e-5f);
    }

    // Test 3: an entity with only camera_matrices is left untouched
    {
        const components::camera_matrices custom{ glm::mat4(2.0f), glm::mat4(3.0f), { 0.1f, 0.2f, 0.3f, 0.4f } };
        entity e = g->entities().create(at(1.0f));
        g->entities().add_component<components::camera_matrices>(e, custom);
        update();

        expect_matrices_near(matrices(e), custom);
        EXPECT_FALSE(g->entities().has_component<components::camera>(e));
    }
}

//==============================================================================
//                        Invalid Values
//==============================================================================

TEST_F(CameraSystemTests, InvalidValuesAreGuarded)
{
    entity e = spawn(at(1.0f));
    entity after = spawn(at(1.0f));
    update();
    [[maybe_unused]] const components::camera_matrices last = matrices(e);

    float x = 1.0f;
    for (const components::camera &invalid : invalid_cameras())
    {
        x += 1.0f;
        cam(e) = invalid;
        local(e).position.x = x;
        local(after).position.x = x;

#ifndef NDEBUG
        EXPECT_DEATH(systems::camera_system(*g), "camera has invalid values");
#else
        update();
        expect_matrices_near(matrices(e), last);
        EXPECT_NEAR(matrices(after).view[3].x, -x, 1e-5f);
#endif
    }
}

TEST_F(CameraSystemTests, InvalidFromTheStart)
{
    components::camera invalid;
    invalid.fov = 0.0f;
    [[maybe_unused]] entity e = spawn(at(1.0f), invalid);

#ifndef NDEBUG
    EXPECT_DEATH(systems::camera_system(*g), "camera has invalid values");
#else
    update();
    expect_matrices_near(matrices(e), components::camera_matrices{});
#endif
}

//==============================================================================
//                        Engine Registration
//==============================================================================

TEST_F(CameraSystemTests, EngineRunsAfterTransformSystem)
{
    entity e = spawn(at(1.0f));
    g->register_system<components::camera>("zoom", [e](game &game_)
    { game_.entities().get_component<components::camera>(e)->fov = 1.0f; });
    g->register_system<components::transform>("move",
                                              [e](game &game_) { game_.entities().transform(e)->position.x = 5.0f; });

    test_run_systems(*g);

    EXPECT_NEAR(matrices(e).view[3].x, -5.0f, 1e-5f);
    expect_mat4_near(matrices(e).projection, glm::perspective(1.0f, window_aspect(), 0.1f, 100.0f));
}

TEST_F(CameraSystemTests, MouseAimingRunsBeforeTheCamera)
{
    entity e = spawn(at(1.0f));
    update();

    float seen_by_aim = 0.0f;
    g->register_system<const components::camera_matrices, components::transform>("aim", [&, e](game &game_)
    {
        seen_by_aim = game_.entities().get_component<components::camera_matrices>(e)->view[3].x;
        game_.entities().transform(e)->position.x = 5.0f;
    });

    test_run_systems(*g);

    EXPECT_NEAR(seen_by_aim, -1.0f, 1e-5f);
    EXPECT_NEAR(matrices(e).view[3].x, -5.0f, 1e-5f);
}

TEST_F(CameraSystemTests, ShakeAfterCameraSystemKeepsItsChange)
{
    entity e = spawn(at(1.0f));
    g->register_system<components::camera_matrices>("shake", [e](game &game_)
    { game_.entities().get_component<components::camera_matrices>(e)->view[3].x += 0.5f; });
    g->run_before("camera_system", "shake");

    test_run_systems(*g);

    EXPECT_NEAR(matrices(e).view[3].x, -0.5f, 1e-5f);
}

TEST_F(CameraSystemTests, CustomCameraCanBeActive)
{
    const components::camera_matrices custom{ glm::mat4(2.0f), glm::mat4(3.0f), { 0.1f, 0.2f, 0.3f, 0.4f } };

    // Test 1: only camera_matrices
    entity fresh = g->entities().create(at(1.0f));
    g->entities().add_component<components::camera_matrices>(fresh);

    // Test 2: an engine camera turned into a custom one
    entity converted = spawn(at(1.0f));
    g->entities().remove_component<components::camera>(converted);
    g->entities().add_component<components::camera_matrices>(converted);

    g->register_system<components::camera_matrices>("custom", [=](game &game_)
    {
        for (entity e : { fresh, converted })
            *game_.entities().get_component<components::camera_matrices>(e) = custom;
    });

    test_run_systems(*g);

    for (entity e : { fresh, converted })
    {
        expect_matrices_near(matrices(e), custom);
        g->set_active_camera(e);
        EXPECT_EQ(g->active_camera(), e);
    }
}

//==============================================================================
//                        Moved-From Game
//==============================================================================

TEST_F(CameraSystemTests, MovedFromGameIsGuarded)
{
    game moved(std::move(*g));

#ifndef NDEBUG
    EXPECT_DEATH(systems::camera_system(*g), "called on a moved-from game");
#else
    systems::camera_system(*g);
    EXPECT_EQ(g->window(), nullptr);
#endif
}
