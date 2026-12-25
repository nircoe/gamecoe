#include <gamecoe/component/camera.hpp>
#include <gamecoe/component/camera_matrices.hpp>
#include <gamecoe/component/parent_child.hpp>
#include <gamecoe/component/scene_tag.hpp>
#include <gamecoe/component/transform.hpp>
#include <gamecoe/component/world_transform.hpp>
#include <gamecoe/core/game.hpp>
#include <gamecoe/entity/command_buffer.hpp>
#include <gamecoe/entity/entities.hpp>
#include <support/scene_id.hpp>
#include <support/test_utils.hpp>
#include <gtest/gtest.h>
#include <algorithm>
#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

using namespace gamecoe;

namespace gamecoe
{
    void test_prepare_to_play(game &g)
    {
        g.prepare_to_play();
    }
    void test_run_systems(game &g)
    {
        if (!g.m_playing && g.m_window) g.prepare_to_play();
        g.run_systems();
    }
} // namespace gamecoe

#define SKIP_IF_NO_GAME(result)                                                                                        \
    SKIP_IF_NOT((result).has_value(), "game::create() failed - no display/GL context available")

#define EXPECT_SCENE_UNREGISTERED_DEATH(call) EXPECT_DEATH(call, "scene is not registered")

namespace
{
    constexpr scene_id scene_a = scene_id::test_scene1;
    constexpr scene_id scene_b = scene_id::test_scene2;
    constexpr scene_id scene_c = scene_id::test_scene3;

    void build_scene_a(command_buffer &buf)
    {
        buf.spawn();
        buf.spawn();
        buf.spawn();
    }
    void build_scene_b(command_buffer &buf)
    {
        buf.spawn();
    }
    void build_scene_c(command_buffer &buf)
    {
        buf.spawn();
        buf.spawn();
    }

    struct marker
    {
        int value;
    };
    struct world_transform_marker
    {
        int value;
    };
    struct camera_matrices_marker
    {
        int value;
    };

    std::vector<int> g_system_order;
    void free_function_system(game &)
    {
        g_system_order.push_back(2);
    }
    auto push_order(int value)
    {
        return [value](game &) { g_system_order.push_back(value); };
    }

    void build_scene_hierarchy(command_buffer &buf)
    {
        command_buffer::placeholder parent = buf.spawn();
        command_buffer::placeholder child = buf.spawn();
        buf.add<marker>(child, marker{ 5 });
        buf.set_parent(child, parent);
    }

    std::size_t count_scene_entities(game &g, scene_id id)
    {
        return g.scene_entities(id).size();
    }

    std::size_t count_active_scene_entities(game &g, scene_id id)
    {
        std::size_t count = 0;
        g.entities().for_each<components::scene_tag>([id, &count](entity, const components::scene_tag &tag)
        {
            if (tag.id == id) ++count;
        });
        return count;
    }

    std::pair<entity, entity> setup_two_scenes(game &g)
    {
        g.create_scene(scene_a, build_scene_a);
        g.create_scene(scene_b, build_scene_b);
        test_prepare_to_play(g);
        g.load_scene(scene_a);
        g.activate_scene(scene_a);
        g.load_scene(scene_b);
        g.activate_scene(scene_b);
        return { g.scene_entities(scene_a)[0], g.scene_entities(scene_b)[0] };
    }
} // namespace

//==============================================================================
//              GameTests - game class tests
//==============================================================================

class GameTests : public ::testing::Test
{
protected:
    std::optional<game> g;

    void SetUp() override
    {
        test_utils::init_headless_gl();
        auto result = game::create(::testing::UnitTest::GetInstance()->current_test_info()->name());
        SKIP_IF_NO_GAME(result);
        g.emplace(std::move(*result));
    }

    void restart_game()
    {
        g.reset();
        test_utils::init_headless_gl();
        auto result = game::create(::testing::UnitTest::GetInstance()->current_test_info()->name());
        ASSERT_TRUE(result.has_value());
        g.emplace(std::move(*result));
    }
};

//==============================================================================
//                        Scene Lifecycle
//==============================================================================

TEST_F(GameTests, PrePlayCallsAreDeferredUntilPrepareToPlay)
{
    g->create_scene(scene_a, build_scene_a);
    const std::size_t before = g->entities().size();

    // Pre-play: queued, not executed yet.
    g->load_scene(scene_a);
    EXPECT_EQ(g->status(scene_a), scene_status::unloaded);
    EXPECT_EQ(g->entities().size(), before);

    g->activate_scene(scene_a);
    EXPECT_EQ(g->status(scene_a), scene_status::unloaded);
    EXPECT_EQ(g->entities().size(), before);

    // Draining replays both queued ops in order.
    test_prepare_to_play(*g);
    EXPECT_EQ(g->status(scene_a), scene_status::active);
    EXPECT_EQ(count_scene_entities(*g, scene_a), 3u);
}

TEST_F(GameTests, SceneLifecycleTransitions)
{
    g->create_scene(scene_a, build_scene_a);
    test_prepare_to_play(*g);
    EXPECT_EQ(g->status(scene_a), scene_status::unloaded);
    EXPECT_EQ(to_string(scene_a), "TestScene1");

    g->load_scene(scene_a);
    EXPECT_EQ(g->status(scene_a), scene_status::loaded);

    g->activate_scene(scene_a);
    EXPECT_EQ(g->status(scene_a), scene_status::active);

    g->deactivate_scene(scene_a);
    EXPECT_EQ(g->status(scene_a), scene_status::inactive);

    g->activate_scene(scene_a);
    EXPECT_EQ(g->status(scene_a), scene_status::active);

    g->unload_scene(scene_a);
    EXPECT_EQ(g->status(scene_a), scene_status::unloaded);
}

TEST_F(GameTests, LoadDefersFlushUntilActivate)
{
    g->create_scene(scene_a, build_scene_a);
    test_prepare_to_play(*g);
    const std::size_t before = g->entities().size();
    g->load_scene(scene_a);
    EXPECT_EQ(g->entities().size(), before);

    g->activate_scene(scene_a);
    EXPECT_EQ(g->entities().size(), before + 3u);
    EXPECT_EQ(count_scene_entities(*g, scene_a), 3u);

    g->entities().for_each_all<components::scene_tag>([this](entity e, const components::scene_tag &tag)
    {
        EXPECT_EQ(tag.id, scene_a);
        EXPECT_TRUE(g->entities().is_active(e));
    });
}

TEST_F(GameTests, DeactivateReactivateMovesPartitions)
{
    g->create_scene(scene_a, build_scene_a);
    test_prepare_to_play(*g);
    g->load_scene(scene_a);
    g->activate_scene(scene_a);

    std::vector<entity> entities_a = g->scene_entities(scene_a);
    ASSERT_EQ(entities_a.size(), 3u);

    g->deactivate_scene(scene_a);
    for (entity e : entities_a)
    {
        EXPECT_TRUE(g->entities().valid(e));
        EXPECT_FALSE(g->entities().is_active(e));
    }
    EXPECT_EQ(count_active_scene_entities(*g, scene_a), 0u);
    EXPECT_EQ(count_scene_entities(*g, scene_a), 3u);

    g->activate_scene(scene_a);
    EXPECT_EQ(count_active_scene_entities(*g, scene_a), 3u);
}

TEST_F(GameTests, DeactivateReactivateSkipsIndividuallyDeactivated)
{
    g->create_scene(scene_a, build_scene_a);
    test_prepare_to_play(*g);
    g->load_scene(scene_a);
    g->activate_scene(scene_a);

    std::vector<entity> entities_a = g->scene_entities(scene_a);
    ASSERT_EQ(entities_a.size(), 3u);

    entity individually_deactivated = entities_a[0];
    g->entities().deactivate(individually_deactivated);

    g->deactivate_scene(scene_a);
    g->activate_scene(scene_a);

    // activate_scene() only lifts the scene pause. This entity's own deactivate() still holds.
    EXPECT_FALSE(g->entities().is_active(individually_deactivated));
    EXPECT_EQ(count_active_scene_entities(*g, scene_a), 2u);
}

TEST_F(GameTests, ActivateSceneFlushesHierarchyAndNonTransformComponents)
{
    g->create_scene(scene_a, build_scene_hierarchy);
    test_prepare_to_play(*g);
    g->load_scene(scene_a);
    g->activate_scene(scene_a);

    std::vector<entity> entities_a = g->scene_entities(scene_a);
    ASSERT_EQ(entities_a.size(), 2u);

    entity real_parent = entity::invalid();
    entity real_child = entity::invalid();
    for (entity e : entities_a)
        (g->entities().has_component<marker>(e) ? real_child : real_parent) = e;

    ASSERT_NE(real_parent, entity::invalid());
    ASSERT_NE(real_child, entity::invalid());
    ASSERT_TRUE(g->entities().has_component<components::parent>(real_child));
    EXPECT_EQ(g->entities().get_component<components::parent>(real_child)->handle, real_parent);
    EXPECT_EQ(g->entities().get_component<marker>(real_child)->value, 5);
    ASSERT_NE(g->entities().get_component<components::scene_tag>(real_parent), nullptr);
    EXPECT_EQ(g->entities().get_component<components::scene_tag>(real_parent)->id, scene_a);
    ASSERT_NE(g->entities().get_component<components::scene_tag>(real_child), nullptr);
    EXPECT_EQ(g->entities().get_component<components::scene_tag>(real_child)->id, scene_a);

    g->deactivate_scene(scene_a);
    EXPECT_FALSE(g->entities().is_active(real_parent));
    EXPECT_FALSE(g->entities().is_active(real_child));

    g->activate_scene(scene_a);
    EXPECT_TRUE(g->entities().is_active(real_parent));
    EXPECT_TRUE(g->entities().is_active(real_child));
}

TEST_F(GameTests, MultipleActiveScenesShareOneRegistry)
{
    g->create_scene(scene_a, build_scene_a);
    g->create_scene(scene_b, build_scene_b);
    test_prepare_to_play(*g);

    const auto count_transforms = [this]
    {
        std::size_t count = 0;
        for ([[maybe_unused]] auto [e, t] : g->entities().extract<components::transform>())
            ++count;
        return count;
    };
    const std::size_t before = count_transforms();

    g->load_scene(scene_a);
    g->activate_scene(scene_a);
    g->load_scene(scene_b);
    g->activate_scene(scene_b);

    EXPECT_EQ(count_transforms(), before + 4u);

    ASSERT_EQ(g->scene_entities(scene_a).size(), 3u);
    ASSERT_EQ(g->scene_entities(scene_b).size(), 1u);
}

//==============================================================================
//                        Unload
//==============================================================================

TEST_F(GameTests, UnloadDestroysSceneEntities)
{
    g->create_scene(scene_a, build_scene_a);
    g->create_scene(scene_b, build_scene_b);
    test_prepare_to_play(*g);
    g->load_scene(scene_a);
    g->activate_scene(scene_a);
    g->load_scene(scene_b);
    g->activate_scene(scene_b);

    g->unload_scene(scene_a);
    EXPECT_EQ(count_scene_entities(*g, scene_a), 0u);
    EXPECT_EQ(count_scene_entities(*g, scene_b), 1u);
    EXPECT_EQ(g->status(scene_a), scene_status::unloaded);
}

TEST_F(GameTests, UnloadDestroysParentedSceneEntities)
{
    g->create_scene(scene_a, build_scene_a);
    test_prepare_to_play(*g);
    g->load_scene(scene_a);
    g->activate_scene(scene_a);

    std::vector<entity> entities_a = g->scene_entities(scene_a);
    ASSERT_EQ(entities_a.size(), 3u);
    g->entities().set_parent(entities_a[1], entities_a[0]);

    // A parented child gets destroyed via its parent's cascade before unload_scene()'s own
    // loop reaches it. The count must still land on 0, not crash on the already-dead handle.
    g->unload_scene(scene_a);

    EXPECT_EQ(count_scene_entities(*g, scene_a), 0u);
    for (entity e : entities_a)
        EXPECT_FALSE(g->entities().valid(e));
}

TEST_F(GameTests, UnloadSparesEntitiesAdoptedIntoAnotherScene)
{
    g->create_scene(scene_a, build_scene_a);
    g->create_scene(scene_b, build_scene_b);
    test_prepare_to_play(*g);
    g->load_scene(scene_a);
    g->activate_scene(scene_a);
    g->load_scene(scene_b);
    g->activate_scene(scene_b);

    std::vector<entity> entities_a = g->scene_entities(scene_a);
    ASSERT_EQ(entities_a.size(), 3u);
    entity a0 = entities_a[0], a1 = entities_a[1], a2 = entities_a[2];
    entity b0 = g->scene_entities(scene_b)[0];

    g->entities().set_parent(a0, b0);

    entity C = g->create_entity(scene_b);
    g->entities().set_parent(C, a1);

    g->unload_scene(scene_a);

    // a0 was moved into scene B, so unloading scene A must not destroy it.
    EXPECT_TRUE(g->entities().valid(a0));
    EXPECT_TRUE(g->entities().is_active(a0));
    ASSERT_NE(g->entities().get_component<components::scene_tag>(a0), nullptr);
    EXPECT_EQ(g->entities().get_component<components::scene_tag>(a0)->id, scene_b);

    ASSERT_TRUE(g->entities().valid(b0));
    const components::children *b0_children = g->entities().get_component<components::children>(b0);
    ASSERT_NE(b0_children, nullptr);
    EXPECT_NE(std::find(b0_children->handles.begin(), b0_children->handles.end(), a0), b0_children->handles.end());

    EXPECT_FALSE(g->entities().valid(a1));
    EXPECT_FALSE(g->entities().valid(a2));
    EXPECT_FALSE(g->entities().valid(C));

    EXPECT_EQ(g->status(scene_b), scene_status::active);
    EXPECT_EQ(count_scene_entities(*g, scene_b), 2u);
}

TEST_F(GameTests, UnloadThenReloadDoesNotDoubleQueue)
{
    g->create_scene(scene_a, build_scene_a);
    test_prepare_to_play(*g);
    g->load_scene(scene_a);
    g->unload_scene(scene_a);
    EXPECT_EQ(count_scene_entities(*g, scene_a), 0u);
    EXPECT_EQ(g->status(scene_a), scene_status::unloaded);

    g->load_scene(scene_a);
    g->activate_scene(scene_a);
    // 3, not 6: proves unload_scene() cleared the pending command_buffer, not double-queued it
    EXPECT_EQ(count_scene_entities(*g, scene_a), 3u);
}

//==============================================================================
//                        Entity Creation
//==============================================================================

TEST_F(GameTests, CreateEntityTagsScene)
{
    g->create_scene(scene_a, build_scene_a);
    test_prepare_to_play(*g);
    g->load_scene(scene_a);
    g->activate_scene(scene_a);

    components::transform t;
    t.position = glm::vec3(1.0f, 2.0f, 3.0f);

    entity e = g->create_entity(scene_a, t, marker{ 7 });

    ASSERT_TRUE(g->entities().valid(e));
    ASSERT_NE(g->entities().get_component<components::scene_tag>(e), nullptr);
    EXPECT_EQ(g->entities().get_component<components::scene_tag>(e)->id, scene_a);
    ASSERT_NE(g->entities().get_component<marker>(e), nullptr);
    EXPECT_EQ(g->entities().get_component<marker>(e)->value, 7);
    EXPECT_EQ(g->entities().transform(e)->position, t.position);
    EXPECT_TRUE(g->entities().is_active(e));

    g->deactivate_scene(scene_a);
    EXPECT_FALSE(g->entities().is_active(e));

    g->activate_scene(scene_a);
    EXPECT_TRUE(g->entities().is_active(e));
}

//==============================================================================
//                        Cross-Scene Parenting
//==============================================================================

TEST_F(GameTests, SetParentAcrossScenesAdoptsIntoParentScene)
{
    auto [P, C] = setup_two_scenes(*g);
    g->entities().set_parent(C, P);

    // C now carries scene A's tag, since it was reparented under P.
    ASSERT_NE(g->entities().get_component<components::scene_tag>(C), nullptr);
    EXPECT_EQ(g->entities().get_component<components::scene_tag>(C)->id, scene_a);
    EXPECT_EQ(count_scene_entities(*g, scene_a), 4u);
    EXPECT_EQ(count_scene_entities(*g, scene_b), 0u);

    g->deactivate_scene(scene_a);
    EXPECT_FALSE(g->entities().is_active(P));
    EXPECT_FALSE(g->entities().is_active(C));

    // C no longer carries scene B's tag, so deactivating B has no effect on it.
    g->deactivate_scene(scene_b);

    g->activate_scene(scene_a);
    EXPECT_TRUE(g->entities().is_active(P));
    EXPECT_TRUE(g->entities().is_active(C));
    EXPECT_EQ(g->status(scene_b), scene_status::inactive);

    g->activate_scene(scene_b);
    g->deactivate_scene(scene_b);
    // C belongs to scene A now, so deactivating scene B must not touch it.
    EXPECT_TRUE(g->entities().is_active(C));
}

TEST_F(GameTests, AdoptedOutOfPausedSceneLeavesOldSceneBehind)
{
    auto [P, C] = setup_two_scenes(*g);

    // Test 1: adopted out of a paused scene, the entity follows its new scene
    {
        g->deactivate_scene(scene_b);
        g->entities().set_parent(C, P);
        ASSERT_NE(g->entities().get_component<components::scene_tag>(C), nullptr);
        EXPECT_EQ(g->entities().get_component<components::scene_tag>(C)->id, scene_a);
        EXPECT_TRUE(g->entities().is_active(C));
        EXPECT_EQ(count_scene_entities(*g, scene_a), 4u);
        EXPECT_EQ(count_scene_entities(*g, scene_b), 0u);

        g->activate_scene(scene_b);
        EXPECT_EQ(g->status(scene_b), scene_status::active);
        EXPECT_EQ(g->entities().get_component<components::scene_tag>(C)->id, scene_a);
        EXPECT_TRUE(g->entities().is_active(C));

        g->deactivate_scene(scene_a);
        EXPECT_FALSE(g->entities().is_active(C));
        g->activate_scene(scene_a);
        EXPECT_TRUE(g->entities().is_active(C));
    }

    // Test 2: unloading the old paused scene leaves the adopted entity alone
    {
        g->deactivate_scene(scene_b);
        g->unload_scene(scene_b);
        EXPECT_TRUE(g->entities().valid(C));
        EXPECT_TRUE(g->entities().is_active(C));
        ASSERT_NE(g->entities().get_component<components::scene_tag>(C), nullptr);
        EXPECT_EQ(g->entities().get_component<components::scene_tag>(C)->id, scene_a);
        EXPECT_EQ(g->status(scene_b), scene_status::unloaded);

        g->deactivate_scene(scene_a);
        EXPECT_FALSE(g->entities().is_active(C));
        g->activate_scene(scene_a);
        EXPECT_TRUE(g->entities().is_active(C));
    }

    // Test 3: reloading a scene that was unloaded while paused starts unpaused
    {
        g->load_scene(scene_b);
        g->activate_scene(scene_b);
        EXPECT_EQ(count_active_scene_entities(*g, scene_b), 1u);
        entity C2 = g->scene_entities(scene_b)[0];
        EXPECT_TRUE(g->entities().is_active(C2));

        g->deactivate_scene(scene_b);
        EXPECT_FALSE(g->entities().is_active(C2));
        g->activate_scene(scene_b);
        EXPECT_TRUE(g->entities().is_active(C2));
    }
}

TEST_F(GameTests, AdoptedIntoPausedSceneWaitsForResume)
{
    auto [P, C] = setup_two_scenes(*g);

    // Test 1: an entity adopted into a paused scene stays inactive until the scene resumes
    {
        g->deactivate_scene(scene_a);
        g->entities().set_parent(C, P);
        ASSERT_NE(g->entities().get_component<components::scene_tag>(C), nullptr);
        EXPECT_EQ(g->entities().get_component<components::scene_tag>(C)->id, scene_a);
        EXPECT_FALSE(g->entities().is_active(C));
        EXPECT_EQ(count_scene_entities(*g, scene_b), 0u);

        g->entities().remove_parent(C);
        EXPECT_FALSE(g->entities().is_active(C));

        g->activate_scene(scene_a);
        EXPECT_TRUE(g->entities().is_active(C));
    }
}

//==============================================================================
//                        Accessors
//==============================================================================

TEST_F(GameTests, Accessors)
{
    // Test 1: has_scene() and window()
    {
        EXPECT_FALSE(g->has_scene(scene_a));
        g->create_scene(scene_a, build_scene_a);
        EXPECT_TRUE(g->has_scene(scene_a));

        EXPECT_NE(g->window(), nullptr);
    }

    // Test 2: scene layer round trip and clamp
    {
        ASSERT_NO_FATAL_FAILURE(restart_game());

        g->create_scene(scene_a, build_scene_a, 5);
        EXPECT_EQ(g->scene_layer(scene_a), 5);

        g->set_scene_layer(scene_a, -10);
        EXPECT_EQ(g->scene_layer(scene_a), -10);

        // Out of std::int8_t range [-128, 127] - clamped rather than silently truncated.
        g->set_scene_layer(scene_a, 500);
        EXPECT_EQ(g->scene_layer(scene_a), 127);

        g->create_scene(scene_b, build_scene_b, -500);
        EXPECT_EQ(g->scene_layer(scene_b), -128);
    }

#ifdef NDEBUG
    // Test 3: scene_entities() on an unregistered scene returns empty
    {
        ASSERT_NO_FATAL_FAILURE(restart_game());

        EXPECT_TRUE(g->scene_entities(scene_a).empty());
    }
#endif
}

//==============================================================================
//                        Freeze
//==============================================================================

TEST_F(GameTests, FreezeSceneBasics)
{
    setup_two_scenes(*g);
    std::vector<entity> entities_a = g->scene_entities(scene_a);

    // Test 1: a frozen scene stays active but is hidden from extract() and for_each()
    {
        g->freeze_scene(scene_a);
        EXPECT_TRUE(g->is_scene_frozen(scene_a));
        EXPECT_FALSE(g->is_scene_frozen(scene_b));
        EXPECT_EQ(g->status(scene_a), scene_status::active);
        for (entity e : entities_a)
            EXPECT_TRUE(g->entities().is_active(e));
        EXPECT_EQ(count_active_scene_entities(*g, scene_a), 0u);
        EXPECT_EQ(count_scene_entities(*g, scene_a), 3u);
        EXPECT_EQ(count_active_scene_entities(*g, scene_b), 1u);
    }

    // Test 2: freezing or unfreezing twice is a no-op
    {
        g->freeze_scene(scene_a);
        EXPECT_TRUE(g->is_scene_frozen(scene_a));

        g->unfreeze_scene(scene_a);
        g->unfreeze_scene(scene_a);
        EXPECT_FALSE(g->is_scene_frozen(scene_a));
    }

    // Test 3: unfreezing makes the scene visible again
    {
        g->freeze_scene(scene_a);
        g->unfreeze_scene(scene_a);
        EXPECT_EQ(count_active_scene_entities(*g, scene_a), 3u);
    }

    // Test 4: an entity created into a frozen scene is frozen at once
    {
        g->freeze_scene(scene_a);
        entity e = g->create_entity(scene_a);
        EXPECT_TRUE(g->entities().valid(e));
        EXPECT_TRUE(g->entities().is_active(e));
        EXPECT_EQ(count_active_scene_entities(*g, scene_a), 0u);
        EXPECT_EQ(count_scene_entities(*g, scene_a), 4u);

        g->unfreeze_scene(scene_a);
        EXPECT_EQ(count_active_scene_entities(*g, scene_a), 4u);
    }
}

TEST_F(GameTests, FreezeScenesListOverloads)
{
    setup_two_scenes(*g);

    g->freeze_scenes({ scene_a, scene_b });
    EXPECT_TRUE(g->is_scene_frozen(scene_a));
    EXPECT_TRUE(g->is_scene_frozen(scene_b));

    g->unfreeze_scenes({ scene_a });
    EXPECT_FALSE(g->is_scene_frozen(scene_a));
    EXPECT_TRUE(g->is_scene_frozen(scene_b));

    // The repeated id is the already-frozen no-op.
    g->freeze_scenes({ scene_a, scene_a });
    EXPECT_TRUE(g->is_scene_frozen(scene_a));

    g->freeze_scenes({});
    g->unfreeze_scenes({});
    EXPECT_TRUE(g->is_scene_frozen(scene_a));
    EXPECT_TRUE(g->is_scene_frozen(scene_b));

    g->unfreeze_scenes({ scene_a, scene_b });
    EXPECT_FALSE(g->is_scene_frozen(scene_a));
    EXPECT_FALSE(g->is_scene_frozen(scene_b));
}

TEST_F(GameTests, FreezeAllExceptSnapshot)
{
    g->create_scene(scene_a, build_scene_a);
    g->create_scene(scene_b, build_scene_b);
    g->create_scene(scene_c, build_scene_c);
    test_prepare_to_play(*g);
    g->load_scene(scene_a);
    g->activate_scene(scene_a);
    g->load_scene(scene_b);
    g->activate_scene(scene_b);
    g->load_scene(scene_c);

    // Test 1: only active scenes are frozen, the kept one and the merely loaded one are not
    {
        g->freeze_all_except(scene_a);
        EXPECT_FALSE(g->is_scene_frozen(scene_a));
        EXPECT_TRUE(g->is_scene_frozen(scene_b));
        EXPECT_FALSE(g->is_scene_frozen(scene_c));
    }

    // Test 2: a scene activated afterwards is not frozen
    {
        g->activate_scene(scene_c);
        EXPECT_FALSE(g->is_scene_frozen(scene_c));
    }

    // Test 3: the list overload keeps every listed scene, and a kept frozen scene stays frozen
    {
        g->freeze_all_except({ scene_a, scene_b });
        EXPECT_FALSE(g->is_scene_frozen(scene_a));
        EXPECT_TRUE(g->is_scene_frozen(scene_b));
        EXPECT_TRUE(g->is_scene_frozen(scene_c));
    }

    // Test 4: an empty list or an unregistered id keeps nothing
    {
        g->unfreeze_all();
        g->freeze_all_except({});
        EXPECT_TRUE(g->is_scene_frozen(scene_a));
        EXPECT_TRUE(g->is_scene_frozen(scene_b));
        EXPECT_TRUE(g->is_scene_frozen(scene_c));

        g->unfreeze_all();
        g->freeze_all_except(static_cast<scene_id>(999));
        EXPECT_TRUE(g->is_scene_frozen(scene_a));
        EXPECT_TRUE(g->is_scene_frozen(scene_b));
        EXPECT_TRUE(g->is_scene_frozen(scene_c));
    }
}

TEST_F(GameTests, UnfreezeAll)
{
    setup_two_scenes(*g);

    // Test 1: clears every frozen scene
    {
        g->freeze_scenes({ scene_a, scene_b });
        g->unfreeze_all();
        EXPECT_FALSE(g->is_scene_frozen(scene_a));
        EXPECT_FALSE(g->is_scene_frozen(scene_b));
    }

    // Test 2: clears a flag set on an inactive scene through entities()
    {
        g->deactivate_scene(scene_b);
        g->entities().set_scene_frozen(scene_b, true);
        ASSERT_TRUE(g->is_scene_frozen(scene_b));

        g->unfreeze_all();
        EXPECT_FALSE(g->is_scene_frozen(scene_b));
    }

    // Test 3: with nothing frozen it does nothing
    {
        g->unfreeze_all();
        EXPECT_FALSE(g->is_scene_frozen(scene_a));
        EXPECT_FALSE(g->is_scene_frozen(scene_b));
    }
}

TEST_F(GameTests, DeactivateAndUnloadClearFreeze)
{
    setup_two_scenes(*g);

    // Test 1: deactivate then activate returns an unfrozen, fully visible scene
    {
        g->freeze_scene(scene_a);
        g->deactivate_scene(scene_a);
        EXPECT_FALSE(g->is_scene_frozen(scene_a));
        EXPECT_FALSE(g->entities().is_scene_frozen(scene_a));

        g->activate_scene(scene_a);
        EXPECT_FALSE(g->is_scene_frozen(scene_a));
        EXPECT_EQ(count_active_scene_entities(*g, scene_a), 3u);
    }

    // Test 2: unload then reload returns an unfrozen, fully visible scene
    {
        std::vector<entity> old_entities = g->scene_entities(scene_a);
        g->freeze_scene(scene_a);
        g->unload_scene(scene_a);
        EXPECT_FALSE(g->is_scene_frozen(scene_a));
        EXPECT_FALSE(g->entities().is_scene_frozen(scene_a));
        for (entity e : old_entities)
            EXPECT_FALSE(g->entities().valid(e));

        g->load_scene(scene_a);
        g->activate_scene(scene_a);
        EXPECT_FALSE(g->is_scene_frozen(scene_a));
        EXPECT_EQ(count_active_scene_entities(*g, scene_a), 3u);
    }

    // Test 3: unloading an inactive or a loaded scene leaves another scene's freeze alone
    {
        g->freeze_scene(scene_b);

        g->deactivate_scene(scene_a);
        g->unload_scene(scene_a);
        EXPECT_FALSE(g->is_scene_frozen(scene_a));
        EXPECT_TRUE(g->is_scene_frozen(scene_b));

        g->load_scene(scene_a);
        g->unload_scene(scene_a);
        EXPECT_FALSE(g->is_scene_frozen(scene_a));
        EXPECT_TRUE(g->is_scene_frozen(scene_b));
    }

    // Test 4: a freeze set directly on entities() for a loaded or an inactive scene doesn't survive activation
    {
        g->load_scene(scene_a);
        g->entities().set_scene_frozen(scene_a, true);
        g->activate_scene(scene_a);
        EXPECT_FALSE(g->is_scene_frozen(scene_a));
        EXPECT_EQ(count_active_scene_entities(*g, scene_a), 3u);

        g->deactivate_scene(scene_a);
        g->entities().set_scene_frozen(scene_a, true);
        g->activate_scene(scene_a);
        EXPECT_FALSE(g->is_scene_frozen(scene_a));
        EXPECT_EQ(count_active_scene_entities(*g, scene_a), 3u);
    }
}

TEST_F(GameTests, PrePlayBulkFreezeCallsAreNoOps)
{
    g->create_scene(scene_a, build_scene_a);
    g->load_scene(scene_a);
    g->activate_scene(scene_a);
    ASSERT_EQ(g->status(scene_a), scene_status::unloaded);

    // No scene is active yet, so these are silent no-ops in both builds.
    g->freeze_all_except(scene_a);
    g->unfreeze_all();
    g->freeze_scenes({});

    test_prepare_to_play(*g);
    EXPECT_EQ(g->status(scene_a), scene_status::active);
    EXPECT_FALSE(g->is_scene_frozen(scene_a));
    EXPECT_EQ(count_active_scene_entities(*g, scene_a), 3u);
}

TEST_F(GameTests, FreezeCoexistsWithOtherSceneApis)
{
    auto [P, C] = setup_two_scenes(*g);

    // Test 1: changing the layer of a frozen scene keeps it frozen and active
    {
        g->freeze_scene(scene_a);
        g->set_scene_layer(scene_a, 5);
        EXPECT_EQ(g->scene_layer(scene_a), 5);
        EXPECT_TRUE(g->is_scene_frozen(scene_a));
        EXPECT_EQ(g->status(scene_a), scene_status::active);
    }

    // Test 2: an entity adopted into a frozen scene is frozen, and visible again once adopted out
    {
        g->entities().set_parent(C, P);
        ASSERT_NE(g->entities().get_component<components::scene_tag>(C), nullptr);
        EXPECT_EQ(g->entities().get_component<components::scene_tag>(C)->id, scene_a);
        EXPECT_TRUE(g->entities().is_active(C));
        EXPECT_EQ(count_active_scene_entities(*g, scene_a), 0u);
        EXPECT_EQ(count_scene_entities(*g, scene_a), 4u);

        entity new_parent = g->create_entity(scene_b);
        g->entities().set_parent(C, new_parent);
        EXPECT_EQ(g->entities().get_component<components::scene_tag>(C)->id, scene_b);
        EXPECT_EQ(count_active_scene_entities(*g, scene_a), 0u);
        EXPECT_EQ(count_scene_entities(*g, scene_a), 3u);
        EXPECT_EQ(count_active_scene_entities(*g, scene_b), 2u);
    }

    // Test 3: unloading another scene leaves the freeze alone
    {
        g->unload_scene(scene_b);
        EXPECT_TRUE(g->is_scene_frozen(scene_a));
    }
}

//==============================================================================
//                        Systems
//==============================================================================

TEST_F(GameTests, SystemsRunOrder)
{
    // Test 1: registered systems run in registration order
    {
        g_system_order.clear();

        g->register_system("first", push_order(1));
        g->register_system("second", free_function_system);
        g->register_system<const components::transform, marker>("third", push_order(3));

        EXPECT_TRUE(g_system_order.empty());

        test_run_systems(*g);
        EXPECT_EQ(g_system_order, (std::vector<int>{ 1, 2, 3 }));

        test_run_systems(*g);
        EXPECT_EQ(g_system_order, (std::vector<int>{ 1, 2, 3, 1, 2, 3 }));
    }

    // Test 2: systems run in scheduled order
    {
        ASSERT_NO_FATAL_FAILURE(restart_game());

        g_system_order.clear();

        g->register_system<const world_transform_marker, const camera_matrices_marker>("render_system", push_order(3));
        g->register_system<const world_transform_marker, camera_matrices_marker>("view_system", push_order(2));
        g->register_system<world_transform_marker>("world_system", push_order(1));

        test_run_systems(*g);
        EXPECT_EQ(g_system_order, (std::vector<int>{ 1, 2, 3 }));

        test_run_systems(*g);
        EXPECT_EQ(g_system_order, (std::vector<int>{ 1, 2, 3, 1, 2, 3 }));
    }

    // Test 3: run_before() overrides the derived order
    {
        ASSERT_NO_FATAL_FAILURE(restart_game());

        g_system_order.clear();

        g->register_system<marker>("w", push_order(1));
        g->register_system<const marker>("r", push_order(2));
        g->run_before("r", "w");

        test_run_systems(*g);
        EXPECT_EQ(g_system_order, (std::vector<int>{ 2, 1 }));
    }

    // Test 4: run_before() resolves forward references
    {
        ASSERT_NO_FATAL_FAILURE(restart_game());

        g_system_order.clear();

        g->run_before("late", "early");
        g->register_system("early", push_order(1));
        g->register_system("late", push_order(2));

        test_run_systems(*g);
        EXPECT_EQ(g_system_order, (std::vector<int>{ 2, 1 }));
    }

    // Test 5: bad run_before() hints are skipped
    {
        ASSERT_NO_FATAL_FAILURE(restart_game());

        g_system_order.clear();

        g->register_system("a", push_order(1));
        g->register_system("b", push_order(2));
        g->run_before("ghost", "a");
        g->run_before("a", "a");
        g->run_before("b", "a");
        g->run_before("a", "b");

        test_run_systems(*g);
        EXPECT_EQ(g_system_order, (std::vector<int>{ 2, 1 }));
    }
}

TEST_F(GameTests, EngineRunsTransformSystem)
{
    const auto world_x = [](game &game_, entity e)
    { return game_.entities().get_component<components::world_transform>(e)->position().x; };

    // Test 1: runs with no user systems
    {
        entity e = g->entities().create();
        g->entities().transform(e)->position.x = 3.0f;

        test_run_systems(*g);
        EXPECT_NEAR(world_x(*g, e), 3.0f, 1e-5f);
    }

    // Test 2: a system that writes transform runs before it
    {
        ASSERT_NO_FATAL_FAILURE(restart_game());

        entity e = g->entities().create();
        g->register_system<components::transform>("move", [e](game &game_)
        { game_.entities().transform(e)->position.x = 4.0f; });

        test_run_systems(*g);
        EXPECT_NEAR(world_x(*g, e), 4.0f, 1e-5f);
    }

    // Test 3: an aiming system runs before it and a world_transform reader after it, in the same frame
    {
        ASSERT_NO_FATAL_FAILURE(restart_game());

        entity e = g->entities().create();
        float seen_by_aim = -1.0f;
        float seen_by_reader = -1.0f;
        g->register_system<const components::world_transform>("read", [&, e](game &game_)
        { seen_by_reader = world_x(game_, e); });
        g->register_system<components::transform, const components::world_transform>("aim", [&, e](game &game_)
        {
            seen_by_aim = world_x(game_, e);
            game_.entities().transform(e)->position.x = 5.0f;
        });

        test_run_systems(*g);
        EXPECT_NEAR(seen_by_aim, 0.0f, 1e-5f);
        EXPECT_NEAR(seen_by_reader, 5.0f, 1e-5f);
    }
}

//==============================================================================
//                        Camera
//==============================================================================

TEST_F(GameTests, DefaultCamera)
{
    const entity camera = g->default_camera();

    ASSERT_TRUE(g->entities().valid(camera));
    EXPECT_TRUE(g->entities().is_active(camera));
    EXPECT_EQ(g->entities().scene(camera), nullptr);
    EXPECT_TRUE(g->entities().has_component<components::camera>(camera));
    EXPECT_TRUE(g->entities().has_component<components::camera_matrices>(camera));
    EXPECT_NEAR(g->entities().transform(camera)->position.x, 0.0f, 1e-5f);
    EXPECT_NEAR(g->entities().transform(camera)->position.y, 0.0f, 1e-5f);
    EXPECT_NEAR(g->entities().transform(camera)->position.z, 10.0f, 1e-5f);
    EXPECT_EQ(g->active_camera(), camera);
}

TEST_F(GameTests, ActiveCameraFallback)
{
    g->create_scene(scene_a, build_scene_a);
    test_prepare_to_play(*g);
    g->load_scene(scene_a);
    g->activate_scene(scene_a);
    const entity fallback = g->default_camera();

    // Test 1: a set camera is returned right away
    {
        const entity camera = g->entities().create();
        g->entities().add_component<components::camera>(camera);
        g->set_active_camera(camera);
        EXPECT_EQ(g->active_camera(), camera);

        g->entities().destroy(camera);
        EXPECT_EQ(g->active_camera(), fallback);
    }

    // Test 2: removing camera takes camera_matrices with it
    {
        const entity camera = g->entities().create();
        g->entities().add_component<components::camera>(camera);
        g->set_active_camera(camera);

        g->entities().remove_component<components::camera>(camera);
        EXPECT_EQ(g->active_camera(), fallback);
    }

    // Test 3: an inactive camera takes over once it's active
    {
        const entity camera = g->entities().create();
        g->entities().add_component<components::camera>(camera);
        g->entities().deactivate(camera);
        g->set_active_camera(camera);
        EXPECT_EQ(g->active_camera(), fallback);

        g->entities().activate(camera);
        EXPECT_EQ(g->active_camera(), camera);
    }

    // Test 4: a scene camera comes back with its scene, keeps its scene_tag and dies with it
    {
        const entity camera = g->create_entity(scene_a, components::transform{}, components::camera{});
        g->set_active_camera(camera);
        ASSERT_NE(g->entities().scene(camera), nullptr);
        EXPECT_EQ(g->entities().scene(camera)->id, scene_a);

        g->deactivate_scene(scene_a);
        EXPECT_EQ(g->active_camera(), fallback);

        g->activate_scene(scene_a);
        EXPECT_EQ(g->active_camera(), camera);
        ASSERT_NE(g->entities().scene(camera), nullptr);
        EXPECT_EQ(g->entities().scene(camera)->id, scene_a);

        g->unload_scene(scene_a);
        EXPECT_FALSE(g->entities().valid(camera));
        EXPECT_EQ(g->active_camera(), fallback);
    }

    // Test 5: both cameras gone
    {
        g->entities().destroy(fallback);
        EXPECT_EQ(g->active_camera(), entity::invalid());
        EXPECT_EQ(g->default_camera(), fallback);
    }
}

TEST_F(GameTests, DefaultCameraParentedToSceneEntityDiesWithIt)
{
    g->create_scene(scene_a, build_scene_a);
    test_prepare_to_play(*g);
    g->load_scene(scene_a);
    g->activate_scene(scene_a);

    g->entities().set_parent(g->default_camera(), g->scene_entities(scene_a)[0]);
    g->unload_scene(scene_a);

    EXPECT_FALSE(g->entities().valid(g->default_camera()));
    EXPECT_EQ(g->active_camera(), entity::invalid());
}

TEST_F(GameTests, SetActiveCameraRejectsBadEntities)
{
    const entity camera = g->entities().create();
    g->entities().add_component<components::camera>(camera);
    g->set_active_camera(camera);

    // Test 1: an invalid entity
    {
#ifndef NDEBUG
        EXPECT_DEATH(g->set_active_camera(entity::invalid()), "entity is not valid");
#else
        g->set_active_camera(entity::invalid());
        EXPECT_EQ(g->active_camera(), camera);
#endif
    }

    // Test 2: an entity without camera_matrices
    {
        const entity plain = g->entities().create();

#ifndef NDEBUG
        EXPECT_DEATH(g->set_active_camera(plain), "entity has no camera_matrices");
#else
        g->set_active_camera(plain);
        EXPECT_EQ(g->active_camera(), camera);
#endif
    }
}

//==============================================================================
//                        Guarded
//==============================================================================

TEST_F(GameTests, CreateSceneDuringPlayIsGuarded)
{
    test_prepare_to_play(*g);

#ifndef NDEBUG
    EXPECT_DEATH(g->create_scene(scene_a, build_scene_a), "cannot be created during game::play");
#else
    // Release: guard-return. The play-phase lock keeps m_scenes storage-stable for the rest of play().
    g->create_scene(scene_a, build_scene_a);
    EXPECT_FALSE(g->has_scene(scene_a));
#endif
}

TEST_F(GameTests, CreateSceneGuarded)
{
    // Test 1: create_scene with a null builder
    {
#ifndef NDEBUG
        EXPECT_DEATH(g->create_scene(scene_b, nullptr), "scene builder is null");
#else
        // Release: guard-return means the scene was never registered.
        g->create_scene(scene_b, nullptr);
        EXPECT_EQ(g->status(scene_b), scene_status::unloaded);
#endif
    }

    // Test 2: create_scene with a duplicate (already registered) scene id
    {
        g->create_scene(scene_a, build_scene_a);

#ifndef NDEBUG
        EXPECT_DEATH(g->create_scene(scene_a, build_scene_b), "scene is already registered");
#else
        // Release: guard-return leaves the original registration untouched, second call is a no-op.
        g->create_scene(scene_a, build_scene_b);
        test_prepare_to_play(*g);
        g->load_scene(scene_a);
        g->activate_scene(scene_a);
        EXPECT_EQ(count_scene_entities(*g, scene_a), 3u);
#endif
    }
}

TEST_F(GameTests, UnregisteredSceneGuarded)
{
    // Test 1: load_scene on an unregistered scene
    {
#ifndef NDEBUG
        EXPECT_SCENE_UNREGISTERED_DEATH(g->load_scene(scene_a));
#else
        // Release: guard-return, no entities flushed for an unregistered scene.
        const std::size_t before = g->entities().size();
        g->load_scene(scene_a);
        EXPECT_EQ(g->status(scene_a), scene_status::unloaded);
        EXPECT_EQ(g->entities().size(), before);
#endif
    }

    // Test 2: activate_scene on an unregistered scene
    {
#ifndef NDEBUG
        EXPECT_SCENE_UNREGISTERED_DEATH(g->activate_scene(scene_a));
#else
        // Release: guard-return, no insertion into m_active_scenes for an unregistered scene.
        g->activate_scene(scene_a);
        EXPECT_EQ(g->status(scene_a), scene_status::unloaded);
#endif
    }

    // Test 3: deactivate_scene on an unregistered scene
    {
#ifndef NDEBUG
        EXPECT_SCENE_UNREGISTERED_DEATH(g->deactivate_scene(scene_a));
#else
        // Release: guard-return, no-op for an unregistered scene.
        g->deactivate_scene(scene_a);
        EXPECT_EQ(g->status(scene_a), scene_status::unloaded);
#endif
    }

    // Test 4: unload_scene on an unregistered scene
    {
#ifndef NDEBUG
        EXPECT_SCENE_UNREGISTERED_DEATH(g->unload_scene(scene_a));
#else
        // Release: guard-return, no-op for an unregistered scene.
        g->unload_scene(scene_a);
        EXPECT_EQ(g->status(scene_a), scene_status::unloaded);
#endif
    }

    // Test 5: status on an unregistered scene id
    {
#ifndef NDEBUG
        EXPECT_SCENE_UNREGISTERED_DEATH((void)g->status(scene_a));
#else
        // Release: guard-return, unregistered id is a well-defined unloaded rather than UB.
        EXPECT_EQ(g->status(scene_a), scene_status::unloaded);
#endif
    }
}

#ifndef NDEBUG
TEST_F(GameTests, SceneEntitiesUnregisteredSceneIsGuarded)
{
    EXPECT_DEATH((void)g->scene_entities(scene_a), "game::scene_entities\\(\\): scene is not registered");
}
#endif

TEST_F(GameTests, RepeatedLoadOrActivateGuarded)
{
    g->create_scene(scene_a, build_scene_a);
    g->create_scene(scene_b, build_scene_b);
    test_prepare_to_play(*g);

    // Test 1: load_scene called again while already loaded
    {
        g->load_scene(scene_a);

#ifndef NDEBUG
        EXPECT_DEATH(g->load_scene(scene_a), "scene is not unloaded");
#else
        // Release: guard-return, second load doesn't double-flush the pending command_buffer.
        g->load_scene(scene_a);
        g->activate_scene(scene_a);
        EXPECT_EQ(count_scene_entities(*g, scene_a), 3u);
#endif
    }

    // Test 2: activate_scene called again while already active
    {
        g->load_scene(scene_b);
        g->activate_scene(scene_b);

#ifndef NDEBUG
        EXPECT_DEATH(g->activate_scene(scene_b), "scene is not loaded or inactive");
#else
        // Release: guard-return, second activate doesn't duplicate the m_active_scenes entry.
        g->activate_scene(scene_b);
        EXPECT_EQ(g->status(scene_b), scene_status::active);
#endif
    }
}

TEST_F(GameTests, InvalidDeactivateOrUnloadGuarded)
{
    g->create_scene(scene_a, build_scene_a);
    g->create_scene(scene_b, build_scene_b);
    test_prepare_to_play(*g);

    // Test 1: deactivate_scene on a scene that's only loaded, not active
    {
        [[maybe_unused]] const std::size_t before = g->entities().size();
        g->load_scene(scene_a);

#ifndef NDEBUG
        EXPECT_DEATH(g->deactivate_scene(scene_a), "scene is not active");
#else
        // Release: guard-return, scene stays loaded, nothing to deactivate since it was never flushed.
        g->deactivate_scene(scene_a);
        EXPECT_EQ(g->status(scene_a), scene_status::loaded);
        EXPECT_EQ(g->entities().size(), before);
#endif
    }

    // Test 2: unload_scene on an already-unloaded scene
    {
#ifndef NDEBUG
        EXPECT_DEATH(g->unload_scene(scene_b), "scene is already unloaded");
#else
        // Release: guard-return, no-op on an already-unloaded scene.
        const std::size_t before = g->entities().size();
        g->unload_scene(scene_b);
        EXPECT_EQ(g->status(scene_b), scene_status::unloaded);
        EXPECT_EQ(g->entities().size(), before);
#endif
    }
}

TEST_F(GameTests, CreateEntityRequiresActiveScene)
{
#ifndef NDEBUG
    g->create_scene(scene_a, build_scene_a);
    g->create_scene(scene_b, build_scene_b);
    test_prepare_to_play(*g);

    EXPECT_DEATH(g->create_entity(static_cast<scene_id>(999)), "scene is not registered");

    g->load_scene(scene_a);
    EXPECT_DEATH(g->create_entity(scene_a), "scene is not active");

    g->load_scene(scene_b);
    g->activate_scene(scene_b);
    g->deactivate_scene(scene_b);
    EXPECT_DEATH(g->create_entity(scene_b), "scene is not active");
#endif

    // create_entity's Comps... pack rejects a transform passed through it (compile-time guard)
    // Uncommenting the line below must fail to compile:
    // g->create_entity(scene_a, components::transform{}, components::transform{});
}

TEST_F(GameTests, FreezeGuarded)
{
    const scene_id unregistered = static_cast<scene_id>(999);

    g->create_scene(scene_a, build_scene_a);
    g->create_scene(scene_b, build_scene_b);
    g->create_scene(scene_c, build_scene_c);
    test_prepare_to_play(*g);
    g->load_scene(scene_a);
    g->activate_scene(scene_a);
    g->load_scene(scene_b);
    g->activate_scene(scene_b);
    g->load_scene(scene_c);

    // Test 1: freeze_scene on an unregistered scene
    {
#ifndef NDEBUG
        EXPECT_SCENE_UNREGISTERED_DEATH(g->freeze_scene(unregistered));
#else
        // Release: guard-return, nothing gets frozen.
        g->freeze_scene(unregistered);
        EXPECT_FALSE(g->entities().is_scene_frozen(unregistered));
#endif
    }

    // Test 2: freeze_scene on a loaded-only scene and on an inactive scene
    {
        g->deactivate_scene(scene_b);

#ifndef NDEBUG
        EXPECT_DEATH(g->freeze_scene(scene_c), "scene is not active");
        EXPECT_DEATH(g->freeze_scene(scene_b), "scene is not active");
#else
        // Release: guard-return, both stay unfrozen and keep their status.
        g->freeze_scene(scene_c);
        g->freeze_scene(scene_b);
        EXPECT_FALSE(g->entities().is_scene_frozen(scene_c));
        EXPECT_FALSE(g->entities().is_scene_frozen(scene_b));
        EXPECT_EQ(g->status(scene_c), scene_status::loaded);
        EXPECT_EQ(g->status(scene_b), scene_status::inactive);
#endif
    }

    // Test 3: unfreeze_scene on an unregistered, a loaded-only and an inactive scene
    {
#ifndef NDEBUG
        EXPECT_SCENE_UNREGISTERED_DEATH(g->unfreeze_scene(unregistered));
        EXPECT_DEATH(g->unfreeze_scene(scene_c), "scene is not active");
        EXPECT_DEATH(g->unfreeze_scene(scene_b), "scene is not active");
#else
        // Release: guard-return, a flag set through entities() on a non-active scene is left alone.
        g->entities().set_scene_frozen(scene_c, true);
        g->unfreeze_scene(unregistered);
        g->unfreeze_scene(scene_c);
        g->unfreeze_scene(scene_b);
        EXPECT_TRUE(g->entities().is_scene_frozen(scene_c));
        EXPECT_EQ(g->status(scene_c), scene_status::loaded);
        EXPECT_EQ(g->status(scene_b), scene_status::inactive);
#endif
    }

    // Test 4: a bad element in the list overloads
    {
        g->activate_scene(scene_b);
        g->unfreeze_all();

#ifndef NDEBUG
        EXPECT_SCENE_UNREGISTERED_DEATH((g->freeze_scenes({ scene_a, unregistered, scene_b })));
        EXPECT_SCENE_UNREGISTERED_DEATH((g->unfreeze_scenes({ scene_a, unregistered, scene_b })));
#else
        // Release: the bad element is skipped and the rest are still applied.
        g->freeze_scenes({ scene_a, unregistered, scene_b });
        EXPECT_TRUE(g->is_scene_frozen(scene_a));
        EXPECT_TRUE(g->is_scene_frozen(scene_b));
        EXPECT_FALSE(g->entities().is_scene_frozen(unregistered));

        g->unfreeze_scenes({ scene_a, unregistered, scene_b });
        EXPECT_FALSE(g->is_scene_frozen(scene_a));
        EXPECT_FALSE(g->is_scene_frozen(scene_b));
#endif
    }

    // Test 5: is_scene_frozen on an unregistered scene
    {
#ifndef NDEBUG
        EXPECT_SCENE_UNREGISTERED_DEATH((void)g->is_scene_frozen(unregistered));
#else
        // Release: guard-return, an unregistered scene is not frozen.
        EXPECT_FALSE(g->is_scene_frozen(unregistered));
#endif
    }
}

TEST_F(GameTests, PrePlayFreezeIsGuarded)
{
    g->create_scene(scene_a, build_scene_a);
    g->load_scene(scene_a);
    g->activate_scene(scene_a);

#ifndef NDEBUG
    EXPECT_DEATH(g->freeze_scene(scene_a), "scene is not active");
#else
    // Release: guard-return, nothing is queued or applied.
    g->freeze_scene(scene_a);
    EXPECT_FALSE(g->entities().is_scene_frozen(scene_a));
#endif
}

TEST_F(GameTests, RunBeforeGuarded)
{
    g_system_order.clear();

    g->register_system("a", push_order(1));
    g->register_system("b", push_order(2));
    test_prepare_to_play(*g);

#ifndef NDEBUG
    EXPECT_DEATH(g->run_before("b", "a"), "cannot be added during game::play");
#else
    g->run_before("b", "a");
    test_run_systems(*g);
    EXPECT_EQ(g_system_order, (std::vector<int>{ 1, 2 }));
#endif
}

TEST_F(GameTests, PrepareToPlayRunsOnce)
{
    g_system_order.clear();

    g->register_system<marker>("w", push_order(1));
    g->register_system<const marker>("r", push_order(2));
    g->run_before("r", "w");
    test_prepare_to_play(*g);

#ifndef NDEBUG
    EXPECT_DEATH(test_prepare_to_play(*g), "already playing");
#else
    test_prepare_to_play(*g);
    test_run_systems(*g);
    EXPECT_EQ(g_system_order, (std::vector<int>{ 2, 1 }));
#endif
}

TEST_F(GameTests, RegisterSystemGuarded)
{
#ifdef NDEBUG
    int calls = 0;
#endif

    // Test 1: registering a null function
    {
        void (*null_system)(game &) = nullptr;

#ifndef NDEBUG
        EXPECT_DEATH(g->register_system("null", null_system), "system function is null");
#else
        g->register_system("null", null_system);
        g->register_system("counter", [&calls](game &) { ++calls; });
        test_run_systems(*g);
        EXPECT_EQ(calls, 1);
#endif
    }

    // Test 2: registering after play started
    {
        test_prepare_to_play(*g);

#ifndef NDEBUG
        EXPECT_DEATH(g->register_system("late", [](game &) { }), "cannot be registered during game::play");
#else
        g_system_order.clear();
        g->register_system("late", push_order(1));
        test_run_systems(*g);
        EXPECT_TRUE(g_system_order.empty());
#endif
    }
}

TEST_F(GameTests, RegisterSystemRejectsDuplicateNames)
{
#ifndef NDEBUG
    g->register_system("dup", [](game &) { });
    EXPECT_DEATH(g->register_system("dup", [](game &) { }), "already registered");
#else
    g_system_order.clear();
    g->register_system("dup", push_order(1));
    g->register_system("dup", push_order(2));
    g->register_system("other", push_order(3));
    test_run_systems(*g);
    EXPECT_EQ(g_system_order, (std::vector<int>{ 1, 3 }));
#endif
}

TEST_F(GameTests, RegisterSystemRejectsEmptyName)
{
#ifndef NDEBUG
    EXPECT_DEATH(g->register_system("", [](game &) { }), "system name is empty");
#else
    g_system_order.clear();
    g->register_system("", push_order(1));
    g->register_system("ok", push_order(2));
    test_run_systems(*g);
    EXPECT_EQ(g_system_order, (std::vector<int>{ 2 }));
#endif
}

TEST_F(GameTests, RegisterSystemRejectsReservedName)
{
#ifndef NDEBUG
    EXPECT_DEATH(g->register_system("transform_system", [](game &) { }), "is reserved for the engine");
    EXPECT_DEATH(g->register_system("camera_system", [](game &) { }), "is reserved for the engine");
#else
    g_system_order.clear();
    g->register_system("transform_system", push_order(1));
    g->register_system("camera_system", push_order(3));
    g->register_system("ok", push_order(2));
    test_run_systems(*g);
    EXPECT_EQ(g_system_order, (std::vector<int>{ 2 }));
#endif
}

TEST_F(GameTests, SecondCreateFailsWhileFirstAlive)
{
#ifndef NDEBUG
    EXPECT_DEATH((void)game::create("SecondCreateFailsWhileFirstAlive.second"), "a game instance is already alive");
#else
    auto result2 = game::create("SecondCreateFailsWhileFirstAlive.second");
    ASSERT_FALSE(result2.has_value());
    EXPECT_EQ(result2.error().code, error_code::game_already_alive);
#endif
}

//==============================================================================
//              GameMoveTests - game move tests
//==============================================================================

class GameMoveTests : public ::testing::Test
{
};

//==============================================================================
//                        Move
//==============================================================================

TEST_F(GameMoveTests, MoveConstruction)
{
    // Test 1: move constructor doesn't double destroy
    {
        test_utils::init_headless_gl();
        auto result = game::create("GameMoveTests.MoveConstructorNoDoubleDestroy", 320, 240, colorcoe::red());
        SKIP_IF_NO_GAME(result);

        game moved(std::move(*result));

        // Different from create()'s default background_color, so this proves state actually
        // transferred, not just that nothing crashed - both destructors run cleanly at scope
        // exit with no double glfwTerminate()/logcoe::shutdown()/soundcoe::shutdown().
        EXPECT_EQ(moved.background_color(), colorcoe::red());
    }

    // Test 2: moved-from game has no window
    {
        test_utils::init_headless_gl();
        auto result = game::create("GameMoveTests.MovedFromGameHasNoWindow");
        SKIP_IF_NO_GAME(result);

        game moved(std::move(*result));
        game &source = *result;

        EXPECT_EQ(source.window(), nullptr);
    }
}

TEST_F(GameMoveTests, SystemsSurviveGameMove)
{
    test_utils::init_headless_gl();
    auto result = game::create("GameMoveTests.SystemsSurviveGameMove");
    SKIP_IF_NO_GAME(result);

    g_system_order.clear();
    int calls = 0;
    result->register_system("counter", [&calls](game &)
    {
        ++calls;
        g_system_order.push_back(1);
    });
    result->register_system("second", push_order(2));
    result->run_before("second", "counter");

    game moved(std::move(*result));

    test_run_systems(moved);
    EXPECT_EQ(calls, 1);
    EXPECT_EQ(g_system_order, (std::vector<int>{ 2, 1 }));

    test_run_systems(*result);
    EXPECT_EQ(calls, 1);
    EXPECT_EQ(g_system_order, (std::vector<int>{ 2, 1 }));
}

TEST_F(GameMoveTests, CameraHandlesSurviveGameMove)
{
    test_utils::init_headless_gl();
    auto result = game::create("GameMoveTests.CameraHandlesSurviveGameMove");
    SKIP_IF_NO_GAME(result);

    const entity fallback = result->default_camera();
    const entity camera = result->entities().create();
    result->entities().add_component<components::camera>(camera);
    result->set_active_camera(camera);

    game moved(std::move(*result));

    EXPECT_EQ(moved.default_camera(), fallback);
    EXPECT_EQ(moved.active_camera(), camera);
}

TEST_F(GameMoveTests, FrozenStateSurvivesGameMove)
{
    test_utils::init_headless_gl();
    auto result = game::create("GameMoveTests.FrozenStateSurvivesGameMove");
    SKIP_IF_NO_GAME(result);

    setup_two_scenes(*result);
    result->freeze_scene(scene_a);

    game moved(std::move(*result));

    EXPECT_TRUE(moved.is_scene_frozen(scene_a));
    EXPECT_FALSE(moved.is_scene_frozen(scene_b));

    EXPECT_EQ(count_active_scene_entities(moved, scene_a), 0u);
    EXPECT_EQ(count_scene_entities(moved, scene_a), 3u);
}

//==============================================================================
//                        Move Guarded
//==============================================================================

TEST_F(GameMoveTests, MovedFromGameGuardsAgainstUse)
{
    test_utils::init_headless_gl();
    auto result = game::create("GameMoveTests.MovedFromGameGuardsAgainstUse");
    SKIP_IF_NO_GAME(result);

    game moved(std::move(*result));
    game &source = *result;

#ifndef NDEBUG
    EXPECT_DEATH(source.set_background_color(colorcoe::blue()), "called on a moved-from game");
    EXPECT_DEATH(source.play(), "called on a moved-from game");
#else
    source.set_background_color(colorcoe::blue());
    source.play();
#endif
}

TEST_F(GameMoveTests, RegisterSystemOnMovedFromGameGuarded)
{
    test_utils::init_headless_gl();
    auto result = game::create("GameMoveTests.RegisterSystemOnMovedFromGameGuarded");
    SKIP_IF_NO_GAME(result);

    game moved(std::move(*result));
    int calls = 0;

#ifndef NDEBUG
    EXPECT_DEATH(result->register_system("moved", [&calls](game &) { ++calls; }), "called on a moved-from game");
#else
    result->register_system("counter", [&calls](game &) { ++calls; });
    test_run_systems(*result);
    EXPECT_EQ(calls, 0);
#endif
}

TEST_F(GameMoveTests, RunBeforeOnMovedFromGameGuarded)
{
    test_utils::init_headless_gl();
    auto result = game::create("GameMoveTests.RunBeforeOnMovedFromGameGuarded");
    SKIP_IF_NO_GAME(result);

    g_system_order.clear();
    result->register_system("a", push_order(1));
    result->register_system("b", push_order(2));

    game moved(std::move(*result));

#ifndef NDEBUG
    EXPECT_DEATH(result->run_before("a", "b"), "called on a moved-from game");
#else
    result->run_before("b", "a");
    test_run_systems(*result);
    EXPECT_TRUE(g_system_order.empty());

    test_run_systems(moved);
    EXPECT_EQ(g_system_order, (std::vector<int>{ 1, 2 }));
#endif
}

TEST_F(GameMoveTests, MovedFromGameGuardsEveryPublicMethod)
{
    test_utils::init_headless_gl();
    auto result = game::create("GameMoveTests.MovedFromGameGuardsEveryPublicMethod");
    SKIP_IF_NO_GAME(result);

    result->create_scene(scene_a, build_scene_a);

    game moved(std::move(*result));
    game &source = *result;
    const game &const_source = source;

#ifndef NDEBUG
    EXPECT_DEATH((void)source.entities(), "called on a moved-from game");
    EXPECT_DEATH((void)const_source.entities(), "called on a moved-from game");
    EXPECT_DEATH((void)const_source.background_color(), "called on a moved-from game");
    EXPECT_DEATH(source.set_log_level(logcoe::LogLevel::DEBUG), "called on a moved-from game");
    EXPECT_DEATH(source.create_scene(scene_c, build_scene_c), "called on a moved-from game");
    EXPECT_DEATH(source.load_scene(scene_a), "called on a moved-from game");
    EXPECT_DEATH(source.activate_scene(scene_a), "called on a moved-from game");
    EXPECT_DEATH(source.deactivate_scene(scene_a), "called on a moved-from game");
    EXPECT_DEATH(source.unload_scene(scene_a), "called on a moved-from game");
    EXPECT_DEATH(source.freeze_scene(scene_a), "called on a moved-from game");
    EXPECT_DEATH(source.unfreeze_scene(scene_a), "called on a moved-from game");
    EXPECT_DEATH(source.freeze_scenes({ scene_a }), "called on a moved-from game");
    EXPECT_DEATH(source.unfreeze_scenes({ scene_a }), "called on a moved-from game");
    EXPECT_DEATH(source.freeze_all_except(scene_a), "called on a moved-from game");
    EXPECT_DEATH(source.freeze_all_except({ scene_a }), "called on a moved-from game");
    EXPECT_DEATH(source.unfreeze_all(), "called on a moved-from game");
    EXPECT_DEATH(source.set_scene_layer(scene_a, 1), "called on a moved-from game");
    EXPECT_DEATH((void)const_source.has_scene(scene_a), "called on a moved-from game");
    EXPECT_DEATH((void)const_source.is_scene_frozen(scene_a), "called on a moved-from game");
    EXPECT_DEATH((void)const_source.status(scene_a), "called on a moved-from game");
    EXPECT_DEATH((void)const_source.scene_layer(scene_a), "called on a moved-from game");
    EXPECT_DEATH((void)const_source.scene_entities(scene_a), "called on a moved-from game");
    EXPECT_DEATH((void)source.create_entity(scene_a), "called on a moved-from game");
    EXPECT_DEATH((void)const_source.default_camera(), "called on a moved-from game");
    EXPECT_DEATH((void)const_source.active_camera(), "called on a moved-from game");
    EXPECT_DEATH(source.set_active_camera(entity::invalid()), "called on a moved-from game");
#else
    (void)source.entities();
    (void)const_source.entities();
    EXPECT_EQ(const_source.background_color(), colorcoe::dark_slate_gray());

    source.set_log_level(logcoe::LogLevel::DEBUG);
    source.create_scene(scene_c, build_scene_c);
    EXPECT_FALSE(const_source.has_scene(scene_c));
    source.load_scene(scene_a);
    source.activate_scene(scene_a);
    source.deactivate_scene(scene_a);
    source.unload_scene(scene_a);
    source.freeze_scene(scene_a);
    source.unfreeze_scene(scene_a);
    source.freeze_scenes({ scene_a });
    source.unfreeze_scenes({ scene_a });
    source.freeze_all_except(scene_a);
    source.freeze_all_except({ scene_a });
    source.unfreeze_all();
    source.set_scene_layer(scene_a, 1);

    EXPECT_FALSE(const_source.has_scene(scene_a));
    EXPECT_FALSE(const_source.is_scene_frozen(scene_a));
    EXPECT_EQ(const_source.status(scene_a), scene_status::unloaded);
    EXPECT_EQ(const_source.scene_layer(scene_a), 0);
    EXPECT_TRUE(const_source.scene_entities(scene_a).empty());
    EXPECT_EQ(source.create_entity(scene_a), entity::invalid());

    source.set_active_camera(entity::invalid());
    EXPECT_EQ(const_source.default_camera(), entity::invalid());
    EXPECT_EQ(const_source.active_camera(), entity::invalid());
#endif
}
