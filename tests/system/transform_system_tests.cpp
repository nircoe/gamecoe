#include <gamecoe/component/transform.hpp>
#include <gamecoe/component/world_transform.hpp>
#include <gamecoe/core/game.hpp>
#include <gamecoe/entity/command_buffer.hpp>
#include <gamecoe/entity/entities.hpp>
#include <gamecoe/entity/entity.hpp>
#include <gamecoe/system/transform_system.hpp>
#include <support/scene_id.hpp>
#include <support/test_utils.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <gtest/gtest.h>
#include <cstddef>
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

    components::transform rotated_at(glm::vec3 position, float degrees, glm::vec3 axis)
    {
        components::transform t;
        t.position = position;
        t.rotation = glm::angleAxis(glm::radians(degrees), glm::normalize(axis));
        return t;
    }

    void build_empty_scene(command_buffer &) { }
} // namespace

//==============================================================================
//             TransformSystemTests - transform hierarchy system tests
//==============================================================================

class TransformSystemTests : public ::testing::Test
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

    void update() { systems::transform_system(*g); }

    entity spawn(const components::transform &t) { return g->entities().create(t); }

    entity spawn_child(entity parent, const components::transform &t)
    {
        entity e = spawn(t);
        g->entities().set_parent(e, parent);
        return e;
    }

    components::transform &local(entity e) { return *g->entities().transform(e); }

    components::world_transform world(entity e) { return *g->entities().get_component<components::world_transform>(e); }
};

//==============================================================================
//                        Hierarchy Walk
//==============================================================================

TEST_F(TransformSystemTests, HierarchyWalk)
{
    // Test 1: no entities yet
    {
        g->entities().clear();
        update();
        EXPECT_EQ(g->entities().size(), 0u);
    }

    // Test 2: root, child and grandchild
    {
        entity root = spawn(rotated_at({ 1.0f, 2.0f, 3.0f }, 90.0f, { 0.0f, 1.0f, 0.0f }));
        entity child = spawn_child(root, rotated_at({ 0.0f, 0.0f, -2.0f }, 30.0f, { 1.0f, 0.0f, 0.0f }));
        entity grandchild = spawn_child(child, at(4.0f));

        update();

        const glm::mat4 root_matrix = local(root).local_matrix();
        const glm::mat4 child_matrix = root_matrix * local(child).local_matrix();
        expect_mat4_near(world(root).model_matrix, root_matrix);
        expect_mat4_near(world(child).model_matrix, child_matrix);
        expect_mat4_near(world(grandchild).model_matrix, child_matrix * local(grandchild).local_matrix());

        // 90 degrees around y turns the child's -z offset into -x.
        expect_vec3_near(world(child).position(), { -1.0f, 2.0f, 3.0f });
    }

    // Test 3: a child created before its parent, next to an unrelated root
    {
        entity child = spawn(at(1.0f));
        entity other = spawn(at(50.0f));
        entity root = spawn(at(10.0f));
        g->entities().set_parent(child, root);

        update();

        expect_vec3_near(world(child).position(), { 11.0f, 0.0f, 0.0f });
        expect_vec3_near(world(other).position(), { 50.0f, 0.0f, 0.0f });
    }

    // Test 4: moving the root moves the whole subtree on the next run
    {
        entity root = spawn(at(1.0f));
        entity child = spawn_child(root, at(1.0f));
        entity sibling = spawn_child(root, at(2.0f));
        entity grandchild = spawn_child(child, at(1.0f));
        update();

        local(root).position.y = 5.0f;
        update();

        expect_vec3_near(world(child).position(), { 2.0f, 5.0f, 0.0f });
        expect_vec3_near(world(sibling).position(), { 3.0f, 5.0f, 0.0f });
        expect_vec3_near(world(grandchild).position(), { 3.0f, 5.0f, 0.0f });
    }
}

TEST_F(TransformSystemTests, DeepChain)
{
    // Deep enough to overflow the call stack if the walk ever becomes recursive. Built leaf first, so
    // set_parent()'s ancestor walk stays short.
    constexpr std::size_t DEPTH = 50000;

    entity leaf = spawn(at(1.0f));
    entity top = leaf;
    for (std::size_t i = 0; i < DEPTH; ++i)
    {
        entity next = spawn(at(1.0f));
        g->entities().set_parent(top, next);
        top = next;
    }

    update();

    expect_vec3_near(world(top).position(), { 1.0f, 0.0f, 0.0f });
    expect_vec3_near(world(leaf).position(), { static_cast<float>(DEPTH + 1), 0.0f, 0.0f });
}

TEST_F(TransformSystemTests, ParentScale)
{
    // Test 1: flipped parent with a rotated child
    {
        components::transform flipped;
        flipped.scale = glm::vec3(-1.0f, 1.0f, 1.0f);
        entity root = spawn(flipped);
        entity child = spawn_child(root, rotated_at(glm::vec3(0.0f), 90.0f, { 0.0f, 1.0f, 0.0f }));

        update();

        const glm::vec3 composed = local(root).rotation * local(child).rotation * glm::vec3(0.0f, 0.0f, -1.0f);
        expect_vec3_near(composed, { -1.0f, 0.0f, 0.0f });
        expect_vec3_near(world(child).forward(), { 1.0f, 0.0f, 0.0f });
    }

    // Test 2: non-uniform parent scale
    {
        components::transform squashed = at(1.0f, 2.0f, 3.0f);
        squashed.scale = glm::vec3(2.0f, 0.5f, 3.0f);
        entity root = spawn(squashed);
        entity child = spawn_child(root, rotated_at({ 1.0f, 1.0f, 1.0f }, 45.0f, { 0.0f, 0.0f, 1.0f }));

        update();

        expect_mat4_near(world(child).model_matrix, local(root).local_matrix() * local(child).local_matrix());
        expect_vec3_near(world(child).position(), { 3.0f, 2.5f, 6.0f });
    }
}

//==============================================================================
//                        Hierarchy Changes
//==============================================================================

TEST_F(TransformSystemTests, HierarchyChanges)
{
    entity a = spawn(at(10.0f));
    entity b = spawn(at(20.0f));
    entity child = spawn_child(a, at(1.0f));
    update();
    expect_vec3_near(world(child).position(), { 11.0f, 0.0f, 0.0f });

    // Test 1: reparent
    {
        g->entities().set_parent(child, b);
        update();
        expect_vec3_near(world(child).position(), { 21.0f, 0.0f, 0.0f });
    }

    // Test 2: unparent
    {
        g->entities().remove_parent(child);
        update();
        expect_vec3_near(world(child).position(), { 1.0f, 0.0f, 0.0f });
    }

    // Test 3: destroying a parent takes its subtree, the rest stays correct
    {
        entity b_child = spawn_child(b, at(2.0f));
        g->entities().set_parent(child, a);
        g->entities().destroy(a);
        local(b).position.x = 30.0f;
        update();

        EXPECT_FALSE(g->entities().valid(child));
        expect_vec3_near(world(b).position(), { 30.0f, 0.0f, 0.0f });
        expect_vec3_near(world(b_child).position(), { 32.0f, 0.0f, 0.0f });
    }
}

//==============================================================================
//                        Frozen and Inactive
//==============================================================================

TEST_F(TransformSystemTests, FrozenSceneIsUpdated)
{
    constexpr scene_id SCENE = scene_id::test_scene1;
    g->create_scene(SCENE, build_empty_scene);
    g->load_scene(SCENE);
    g->activate_scene(SCENE);
    test_prepare_to_play(*g);

    entity root = g->create_entity(SCENE, at(1.0f));
    entity child = spawn_child(root, at(1.0f));
    g->freeze_scene(SCENE);
    ASSERT_TRUE(g->entities().is_frozen(child));

    local(root).position.x = 5.0f;
    update();

    expect_vec3_near(world(root).position(), { 5.0f, 0.0f, 0.0f });
    expect_vec3_near(world(child).position(), { 6.0f, 0.0f, 0.0f });
}

TEST_F(TransformSystemTests, InactiveSubtreeIsSkipped)
{
    entity root = spawn(at(1.0f));
    entity child = spawn_child(root, at(1.0f));
    entity grandchild = spawn_child(child, at(1.0f));
    entity sibling = spawn_child(root, at(2.0f));
    update();

    // Test 1: an inactive child and everything below it keep their old values
    {
        g->entities().deactivate(child);
        local(root).position.x = 10.0f;
        update();

        expect_vec3_near(world(root).position(), { 10.0f, 0.0f, 0.0f });
        expect_vec3_near(world(sibling).position(), { 12.0f, 0.0f, 0.0f });
        expect_vec3_near(world(child).position(), { 2.0f, 0.0f, 0.0f });
        expect_vec3_near(world(grandchild).position(), { 3.0f, 0.0f, 0.0f });
    }

    // Test 2: right again after activate
    {
        g->entities().activate(child);
        update();

        expect_vec3_near(world(child).position(), { 11.0f, 0.0f, 0.0f });
        expect_vec3_near(world(grandchild).position(), { 12.0f, 0.0f, 0.0f });
    }

    // Test 3: an inactive root
    {
        g->entities().deactivate(root);
        local(root).position.x = 20.0f;
        update();
        expect_vec3_near(world(root).position(), { 10.0f, 0.0f, 0.0f });
        expect_vec3_near(world(grandchild).position(), { 12.0f, 0.0f, 0.0f });

        g->entities().activate(root);
        update();
        expect_vec3_near(world(root).position(), { 20.0f, 0.0f, 0.0f });
        expect_vec3_near(world(grandchild).position(), { 22.0f, 0.0f, 0.0f });
    }
}
