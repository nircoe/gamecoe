#include <gamecoe/component/camera.hpp>
#include <gamecoe/component/camera_matrices.hpp>
#include <gamecoe/component/parent_child.hpp>
#include <gamecoe/component/scene_tag.hpp>
#include <gamecoe/component/transform.hpp>
#include <gamecoe/component/world_transform.hpp>
#include <gamecoe/core/game.hpp>
#include <gamecoe/core/input.hpp>
#include <gamecoe/core/time.hpp>
#include <gamecoe/entity/command_buffer.hpp>
#include <gamecoe/entity/entities.hpp>
#include <gamecoe/utils/colors.hpp>
#include <support/scene_id.hpp>
#include <support/test_utils.hpp>
#include <GLFW/glfw3.h>
#include <gtest/gtest.h>
#include <testcoe.hpp>
#include <algorithm>
#include <cstddef>
#include <initializer_list>
#include <optional>
#include <source_location>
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
    constexpr scene_id unregistered = static_cast<scene_id>(999);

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

    scene_builder builder_of(scene_id id)
    {
        if (id == scene_a) return build_scene_a;
        if (id == scene_b) return build_scene_b;
        return build_scene_c;
    }

    // Creates every scene before play starts, then loads and activates them in the given order
    void setup_scenes(game &g, std::initializer_list<scene_id> ids)
    {
        for (scene_id id : ids)
            g.create_scene(id, builder_of(id));
        test_prepare_to_play(g);
        for (scene_id id : ids)
        {
            g.load_scene(id);
            g.activate_scene(id);
        }
    }

    // Fails and closes the window after 10 frames, so a broken quit() can't hang the run
    void add_watchdog(game &g)
    {
        g.register_system("watchdog", [frames = 0](game &) mutable
        {
            if (++frames < 10) return;
            ADD_FAILURE() << "play() is still running after " << frames << " frames";
            glfwSetWindowShouldClose(glfwGetCurrentContext(), GLFW_TRUE);
        });
    }

    // Entities of the scene that for_each() reaches, so neither inactive nor frozen ones
    std::size_t count_visible(game &g, scene_id id)
    {
        std::size_t count = 0;
        g.entities().for_each<components::scene_tag>([id, &count](entity, const components::scene_tag &tag)
        {
            if (tag.id == id) ++count;
        });
        return count;
    }

    void expect_scene(game &g,
                      scene_id id,
                      scene_status status,
                      std::size_t total,
                      std::size_t visible,
                      bool frozen = false,
                      std::source_location where = std::source_location::current())
    {
        const testing::ScopedTrace trace(where.file_name(), static_cast<int>(where.line()), to_string(id));
        EXPECT_EQ(g.status(id), status);
        EXPECT_EQ(g.scene_entities(id).size(), total);
        EXPECT_EQ(count_visible(g, id), visible);
        EXPECT_EQ(g.is_scene_frozen(id), frozen);
    }

    void expect_in_scene(game &g, entity e, scene_id id, std::source_location where = std::source_location::current())
    {
        const testing::ScopedTrace trace(where.file_name(), static_cast<int>(where.line()), to_string(id));
        const components::scene_tag *tag = g.entities().scene(e);
        ASSERT_NE(tag, nullptr);
        EXPECT_EQ(tag->id, id);
    }
} // namespace

//==============================================================================
//              GameTests - game class tests
//==============================================================================

TESTCOE_DESCRIBE_SUITE(GameTests, "Game class tests");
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
        g_system_order.clear();
    }
};

//==============================================================================
//                        Scene Lifecycle
//==============================================================================

TEST_F(GameTests, CallsBeforePlayRunAtPrepare)
{
    g->create_scene(scene_a, build_scene_a);
    g->create_scene(scene_b, build_scene_b);
    g->create_scene(scene_c, build_scene_c);
    const std::size_t before = g->entities().size();

    g->load_scene(scene_a);
    g->activate_scene(scene_a);
    g->load_scene(scene_b);
    g->activate_scene(scene_b);
    g->deactivate_scene(scene_b);
    g->load_scene(scene_c);
    g->unload_scene(scene_c);

    // No scene is active yet, so the bulk freeze calls have nothing to do
    g->freeze_all_except(scene_a);
    g->unfreeze_all();
    g->freeze_scenes({});

    expect_scene(*g, scene_a, scene_status::unloaded, 0, 0);
    expect_scene(*g, scene_b, scene_status::unloaded, 0, 0);
    EXPECT_EQ(g->entities().size(), before);

    test_prepare_to_play(*g);

    expect_scene(*g, scene_a, scene_status::active, 3, 3);
    expect_scene(*g, scene_b, scene_status::inactive, 1, 0);
    expect_scene(*g, scene_c, scene_status::unloaded, 0, 0);
}

TEST_F(GameTests, SceneTransitions)
{
    g->create_scene(scene_a, build_scene_a);
    test_prepare_to_play(*g);
    const std::size_t before = g->entities().size();
    EXPECT_EQ(to_string(scene_a), "TestScene1");
    expect_scene(*g, scene_a, scene_status::unloaded, 0, 0);

    // Test 1: loading only queues the entities, activating creates them
    {
        g->load_scene(scene_a);
        expect_scene(*g, scene_a, scene_status::loaded, 0, 0);
        EXPECT_EQ(g->entities().size(), before);

        g->activate_scene(scene_a);
        expect_scene(*g, scene_a, scene_status::active, 3, 3);
        EXPECT_EQ(g->entities().size(), before + 3u);
    }

    // Test 2: deactivate, activate again and unload
    {
        const std::vector<entity> created = g->scene_entities(scene_a);

        g->deactivate_scene(scene_a);
        expect_scene(*g, scene_a, scene_status::inactive, 3, 0);
        for (entity e : created)
        {
            EXPECT_TRUE(g->entities().valid(e));
            EXPECT_FALSE(g->entities().is_active(e));
        }

        g->activate_scene(scene_a);
        expect_scene(*g, scene_a, scene_status::active, 3, 3);

        g->unload_scene(scene_a);
        expect_scene(*g, scene_a, scene_status::unloaded, 0, 0);
    }

    // Test 3: unloading a loaded scene drops what was queued, so the next load doesn't double it
    {
        g->load_scene(scene_a);
        g->unload_scene(scene_a);
        expect_scene(*g, scene_a, scene_status::unloaded, 0, 0);

        g->load_scene(scene_a);
        g->activate_scene(scene_a);
        expect_scene(*g, scene_a, scene_status::active, 3, 3);
    }

    // Test 4: a scene unloaded while inactive reloads unpaused
    {
        g->deactivate_scene(scene_a);
        g->unload_scene(scene_a);
        g->load_scene(scene_a);
        g->activate_scene(scene_a);
        expect_scene(*g, scene_a, scene_status::active, 3, 3);
    }
}

//==============================================================================
//                        Activate and Pause
//==============================================================================

TEST_F(GameTests, ActivateAppliesBuilder)
{
    g->create_scene(scene_a, build_scene_hierarchy);
    g->create_scene(scene_b, build_scene_b);
    test_prepare_to_play(*g);

    const auto count_transforms = [this]
    { return test_utils::entities_of(g->entities().extract<components::transform>()).size(); };
    const std::size_t before = count_transforms();

    g->load_scene(scene_a);
    g->activate_scene(scene_a);
    g->load_scene(scene_b);
    g->activate_scene(scene_b);

    // All scenes share one registry
    EXPECT_EQ(count_transforms(), before + 3u);
    expect_scene(*g, scene_a, scene_status::active, 2, 2);
    expect_scene(*g, scene_b, scene_status::active, 1, 1);

    // Test 1: hierarchy, components and scene tags come from the builder
    {
        entity real_parent = entity::invalid();
        entity real_child = entity::invalid();
        for (entity e : g->scene_entities(scene_a))
            (g->entities().has_component<marker>(e) ? real_child : real_parent) = e;

        ASSERT_NE(real_parent, entity::invalid());
        ASSERT_NE(real_child, entity::invalid());
        ASSERT_TRUE(g->entities().has_component<components::parent>(real_child));
        EXPECT_EQ(g->entities().get_component<components::parent>(real_child)->handle, real_parent);
        EXPECT_EQ(g->entities().get_component<marker>(real_child)->value, 5);
        expect_in_scene(*g, real_parent, scene_a);
        expect_in_scene(*g, real_child, scene_a);

        g->deactivate_scene(scene_a);
        EXPECT_FALSE(g->entities().is_active(real_parent));
        EXPECT_FALSE(g->entities().is_active(real_child));

        g->activate_scene(scene_a);
        EXPECT_TRUE(g->entities().is_active(real_parent));
        EXPECT_TRUE(g->entities().is_active(real_child));
    }

    // Test 2: create_entity() tags the scene and follows its pause
    {
        components::transform t;
        t.position = glm::vec3(1.0f, 2.0f, 3.0f);

        const entity e = g->create_entity(scene_b, t, marker{ 7 });

        ASSERT_TRUE(g->entities().valid(e));
        expect_in_scene(*g, e, scene_b);
        ASSERT_NE(g->entities().get_component<marker>(e), nullptr);
        EXPECT_EQ(g->entities().get_component<marker>(e)->value, 7);
        test_utils::expect_vec3_near(g->entities().transform(e)->position, t.position);
        EXPECT_TRUE(g->entities().is_active(e));

        g->deactivate_scene(scene_b);
        EXPECT_FALSE(g->entities().is_active(e));

        g->activate_scene(scene_b);
        EXPECT_TRUE(g->entities().is_active(e));
    }
}

TEST_F(GameTests, ActivateKeepsOwnDeactivate)
{
    setup_scenes(*g, { scene_a });
    const entity own = g->scene_entities(scene_a)[0];
    g->entities().deactivate(own);

    g->deactivate_scene(scene_a);
    expect_scene(*g, scene_a, scene_status::inactive, 3, 0);

    g->activate_scene(scene_a);
    expect_scene(*g, scene_a, scene_status::active, 3, 2);
    EXPECT_FALSE(g->entities().is_active(own));
}

//==============================================================================
//                        Unload
//==============================================================================

TEST_F(GameTests, UnloadDestroysOnlyItsOwnEntities)
{
    setup_scenes(*g, { scene_a, scene_b });

    const std::vector<entity> entities_a = g->scene_entities(scene_a);
    ASSERT_EQ(entities_a.size(), 3u);
    const entity a0 = entities_a[0], a1 = entities_a[1], a2 = entities_a[2];
    const entity b0 = g->scene_entities(scene_b)[0];

    g->entities().set_parent(a0, b0);
    // a2 dies with its parent before unload_scene() reaches it
    g->entities().set_parent(a2, a1);
    const entity adopted_into_a = g->create_entity(scene_b);
    g->entities().set_parent(adopted_into_a, a1);

    g->unload_scene(scene_a);

    expect_scene(*g, scene_a, scene_status::unloaded, 0, 0);
    expect_scene(*g, scene_b, scene_status::active, 2, 2);

    // This freezes every scene still listed as active, which must not include the unloaded one
    g->freeze_all_except(scene_b);
    EXPECT_FALSE(g->is_scene_frozen(scene_a));

    EXPECT_FALSE(g->entities().valid(a1));
    EXPECT_FALSE(g->entities().valid(a2));
    EXPECT_FALSE(g->entities().valid(adopted_into_a));

    // a0 moved into scene B, so it stays
    EXPECT_TRUE(g->entities().is_active(a0));
    expect_in_scene(*g, a0, scene_b);
    const components::children *b0_children = g->entities().get_component<components::children>(b0);
    ASSERT_NE(b0_children, nullptr);
    EXPECT_TRUE(std::ranges::contains(b0_children->handles, a0));
}

//==============================================================================
//                        Moving Between Scenes
//==============================================================================

TEST_F(GameTests, AdoptedEntityFollowsItsNewScene)
{
    setup_scenes(*g, { scene_a, scene_b });
    entity parent = g->scene_entities(scene_a)[0];
    entity child = g->scene_entities(scene_b)[0];

    // Test 1: only the new scene's state applies after adoption
    {
        g->entities().set_parent(child, parent);
        expect_in_scene(*g, child, scene_a);
        expect_scene(*g, scene_a, scene_status::active, 4, 4);
        expect_scene(*g, scene_b, scene_status::active, 0, 0);

        g->deactivate_scene(scene_a);
        g->deactivate_scene(scene_b);
        expect_scene(*g, scene_a, scene_status::inactive, 4, 0);

        g->activate_scene(scene_a);
        expect_scene(*g, scene_a, scene_status::active, 4, 4);
        expect_scene(*g, scene_b, scene_status::inactive, 0, 0);

        g->activate_scene(scene_b);
        g->deactivate_scene(scene_b);
        EXPECT_TRUE(g->entities().is_active(child));
    }

    // Test 2: adopted out of a paused scene, then that scene is unloaded and reloaded
    {
        ASSERT_NO_FATAL_FAILURE(restart_game());
        setup_scenes(*g, { scene_a, scene_b });
        parent = g->scene_entities(scene_a)[0];
        child = g->scene_entities(scene_b)[0];

        g->deactivate_scene(scene_b);
        g->entities().set_parent(child, parent);
        EXPECT_TRUE(g->entities().is_active(child));
        expect_scene(*g, scene_a, scene_status::active, 4, 4);
        expect_scene(*g, scene_b, scene_status::inactive, 0, 0);

        g->activate_scene(scene_b);
        expect_scene(*g, scene_b, scene_status::active, 0, 0);
        expect_in_scene(*g, child, scene_a);
        EXPECT_TRUE(g->entities().is_active(child));

        g->deactivate_scene(scene_a);
        EXPECT_FALSE(g->entities().is_active(child));
        g->activate_scene(scene_a);
        EXPECT_TRUE(g->entities().is_active(child));

        g->deactivate_scene(scene_b);
        g->unload_scene(scene_b);
        EXPECT_TRUE(g->entities().is_active(child));
        expect_in_scene(*g, child, scene_a);

        g->deactivate_scene(scene_a);
        EXPECT_FALSE(g->entities().is_active(child));
        g->activate_scene(scene_a);
        EXPECT_TRUE(g->entities().is_active(child));

        g->load_scene(scene_b);
        g->activate_scene(scene_b);
        expect_scene(*g, scene_b, scene_status::active, 1, 1);
        g->deactivate_scene(scene_b);
        expect_scene(*g, scene_b, scene_status::inactive, 1, 0);
        g->activate_scene(scene_b);
        expect_scene(*g, scene_b, scene_status::active, 1, 1);
    }

    // Test 3: adopted into a paused scene, it waits for the scene to resume
    {
        ASSERT_NO_FATAL_FAILURE(restart_game());
        setup_scenes(*g, { scene_a, scene_b });
        parent = g->scene_entities(scene_a)[0];
        child = g->scene_entities(scene_b)[0];

        g->deactivate_scene(scene_a);
        g->entities().set_parent(child, parent);
        EXPECT_FALSE(g->entities().is_active(child));
        expect_scene(*g, scene_a, scene_status::inactive, 4, 0);
        expect_scene(*g, scene_b, scene_status::active, 0, 0);

        g->activate_scene(scene_a);
        expect_scene(*g, scene_a, scene_status::active, 4, 4);
    }
}

//==============================================================================
//                        Freeze
//==============================================================================

TEST_F(GameTests, FreezeOneScene)
{
    setup_scenes(*g, { scene_a, scene_b });

    // Test 1: a frozen scene stays active but is hidden from for_each()
    {
        g->freeze_scene(scene_a);
        expect_scene(*g, scene_a, scene_status::active, 3, 0, true);
        expect_scene(*g, scene_b, scene_status::active, 1, 1);
        for (entity e : g->scene_entities(scene_a))
            EXPECT_TRUE(g->entities().is_active(e));
    }

    // Test 2: freezing or unfreezing twice is a no-op
    {
        g->freeze_scene(scene_a);
        expect_scene(*g, scene_a, scene_status::active, 3, 0, true);

        g->unfreeze_scene(scene_a);
        g->unfreeze_scene(scene_a);
        expect_scene(*g, scene_a, scene_status::active, 3, 3);
    }

    // Test 3: an entity created into a frozen scene is frozen at once
    {
        g->freeze_scene(scene_a);
        const entity e = g->create_entity(scene_a);
        EXPECT_TRUE(g->entities().is_active(e));
        expect_scene(*g, scene_a, scene_status::active, 4, 0, true);
    }

    // Test 4: changing the layer or unloading another scene keeps the freeze
    {
        g->set_scene_layer(scene_a, 5);
        EXPECT_EQ(g->scene_layer(scene_a), 5);
        g->unload_scene(scene_b);
        expect_scene(*g, scene_a, scene_status::active, 4, 0, true);

        g->unfreeze_scene(scene_a);
        expect_scene(*g, scene_a, scene_status::active, 4, 4);
    }
}

TEST_F(GameTests, FreezeListsAndAllExcept)
{
    setup_scenes(*g, { scene_a, scene_b });
    g->create_entity(scene_a);

    const auto expect_frozen =
        [this](bool a, bool b, bool c, std::source_location where = std::source_location::current())
    {
        const testing::ScopedTrace trace(where.file_name(), static_cast<int>(where.line()), "frozen a, b, c");
        EXPECT_EQ(g->entities().is_scene_frozen(scene_a), a);
        EXPECT_EQ(g->entities().is_scene_frozen(scene_b), b);
        EXPECT_EQ(g->entities().is_scene_frozen(scene_c), c);
    };

    // Test 1: the list overloads, with a repeated id and empty lists
    {
        g->freeze_scenes({ scene_a, scene_b });
        expect_frozen(true, true, false);

        g->unfreeze_scenes({ scene_a });
        expect_frozen(false, true, false);

        g->freeze_scenes({ scene_a, scene_a });
        g->freeze_scenes({});
        g->unfreeze_scenes({});
        expect_frozen(true, true, false);

        g->unfreeze_scenes({ scene_a, scene_b });
        expect_frozen(false, false, false);
    }

    ASSERT_NO_FATAL_FAILURE(restart_game());
    g->create_scene(scene_c, build_scene_c);
    setup_scenes(*g, { scene_a, scene_b });
    g->load_scene(scene_c);

    // Test 2: only active scenes are frozen, the kept one and a loaded one are not
    {
        g->freeze_all_except(scene_a);
        expect_frozen(false, true, false);

        g->activate_scene(scene_c);
        expect_frozen(false, true, false);
    }

    // Test 3: every listed scene is kept, and a kept frozen scene stays frozen
    {
        g->freeze_all_except({ scene_a, scene_b });
        expect_frozen(false, true, true);
    }

    // Test 4: an empty list or an unregistered id keeps nothing
    {
        g->unfreeze_all();
        g->freeze_all_except({});
        expect_frozen(true, true, true);

        g->unfreeze_all();
        g->freeze_all_except(unregistered);
        expect_frozen(true, true, true);
    }

    // Test 5: unfreeze_all() also clears a flag set on an inactive scene, and is fine with nothing frozen
    {
        g->deactivate_scene(scene_b);
        g->entities().set_scene_frozen(scene_b, true);
        expect_frozen(true, true, true);

        g->unfreeze_all();
        expect_frozen(false, false, false);
        g->unfreeze_all();
        expect_frozen(false, false, false);
    }
}

TEST_F(GameTests, DeactivateAndUnloadEndFreeze)
{
    setup_scenes(*g, { scene_a, scene_b });

    // Test 1: deactivate then activate returns an unfrozen scene
    {
        g->freeze_scene(scene_a);
        g->deactivate_scene(scene_a);
        expect_scene(*g, scene_a, scene_status::inactive, 3, 0);

        g->activate_scene(scene_a);
        expect_scene(*g, scene_a, scene_status::active, 3, 3);
    }

    // Test 2: unload then reload returns an unfrozen scene
    {
        const std::vector<entity> old_entities = g->scene_entities(scene_a);
        g->freeze_scene(scene_a);
        g->unload_scene(scene_a);
        expect_scene(*g, scene_a, scene_status::unloaded, 0, 0);
        for (entity e : old_entities)
            EXPECT_FALSE(g->entities().valid(e));

        g->load_scene(scene_a);
        g->activate_scene(scene_a);
        expect_scene(*g, scene_a, scene_status::active, 3, 3);
    }

    // Test 3: unloading an inactive or a loaded scene leaves another scene's freeze alone
    {
        g->freeze_scene(scene_b);

        g->deactivate_scene(scene_a);
        g->unload_scene(scene_a);
        g->load_scene(scene_a);
        g->unload_scene(scene_a);

        expect_scene(*g, scene_a, scene_status::unloaded, 0, 0);
        expect_scene(*g, scene_b, scene_status::active, 1, 0, true);
    }

    // Test 4: a freeze set through entities() on a loaded or an inactive scene doesn't survive activation
    {
        g->load_scene(scene_a);
        g->entities().set_scene_frozen(scene_a, true);
        g->activate_scene(scene_a);
        expect_scene(*g, scene_a, scene_status::active, 3, 3);

        g->deactivate_scene(scene_a);
        g->entities().set_scene_frozen(scene_a, true);
        g->activate_scene(scene_a);
        expect_scene(*g, scene_a, scene_status::active, 3, 3);
    }
}

//==============================================================================
//                        Systems
//==============================================================================

TEST_F(GameTests, SystemsRunInScheduledOrder)
{
    const auto run_two_frames = [this](const std::vector<int> &frame)
    {
        std::vector<int> expected = frame;
        expected.insert(expected.end(), frame.begin(), frame.end());

        EXPECT_TRUE(g_system_order.empty());
        test_run_systems(*g);
        test_run_systems(*g);
        EXPECT_EQ(g_system_order, expected);
    };

    // Test 1: unrelated systems, here in registration order
    {
        g_system_order.clear();
        g->register_system("first", push_order(1));
        g->register_system("second", free_function_system);
        g->register_system<const components::transform, marker>("third", push_order(3));
        run_two_frames({ 1, 2, 3 });
    }

    // Test 2: writers run before readers
    {
        ASSERT_NO_FATAL_FAILURE(restart_game());
        g->register_system<const world_transform_marker, const camera_matrices_marker>("render_system", push_order(3));
        g->register_system<const world_transform_marker, camera_matrices_marker>("view_system", push_order(2));
        g->register_system<world_transform_marker>("world_system", push_order(1));
        run_two_frames({ 1, 2, 3 });
    }

    // Test 3: run_before() overrides the derived order
    {
        ASSERT_NO_FATAL_FAILURE(restart_game());
        g->register_system<marker>("w", push_order(1));
        g->register_system<const marker>("r", push_order(2));
        g->run_before("r", "w");
        run_two_frames({ 2, 1 });
    }

    // Test 4: run_before() can name systems that aren't registered yet
    {
        ASSERT_NO_FATAL_FAILURE(restart_game());
        g->run_before("late", "early");
        g->register_system("early", push_order(1));
        g->register_system("late", push_order(2));
        run_two_frames({ 2, 1 });
    }

    // Test 5: bad run_before() hints are skipped
    {
        ASSERT_NO_FATAL_FAILURE(restart_game());
        g->register_system("a", push_order(1));
        g->register_system("b", push_order(2));
        g->run_before("ghost", "a");
        g->run_before("a", "a");
        g->run_before("b", "a");
        g->run_before("a", "b");
        run_two_frames({ 2, 1 });
    }
}

TEST_F(GameTests, EngineRunsTransformSystem)
{
    const auto world_x = [](game &game_, entity e)
    { return game_.entities().get_component<components::world_transform>(e)->position().x; };

    // Test 1: runs with no user systems
    {
        const entity e = g->entities().create();
        g->entities().transform(e)->position.x = 3.0f;

        test_run_systems(*g);
        EXPECT_NEAR(world_x(*g, e), 3.0f, 1e-5f);
    }

    // Test 2: a system that writes transform runs before it
    {
        ASSERT_NO_FATAL_FAILURE(restart_game());

        const entity e = g->entities().create();
        g->register_system<components::transform>("move", [e](game &game_)
        { game_.entities().transform(e)->position.x = 4.0f; });

        test_run_systems(*g);
        EXPECT_NEAR(world_x(*g, e), 4.0f, 1e-5f);
    }

    // Test 3: an aiming system runs before it and a world_transform reader after it, in the same frame
    {
        ASSERT_NO_FATAL_FAILURE(restart_game());

        const entity e = g->entities().create();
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

TEST_F(GameTests, SystemUnloadsSceneMidFrame)
{
    std::size_t seen = 0;
    g->register_system("drop", [](game &game_)
    {
        if (game_.status(scene_b) != scene_status::active) return;
        game_.deactivate_scene(scene_b);
        game_.unload_scene(scene_b);
    });
    g->register_system<const components::scene_tag>("count", [&seen](game &game_)
    { seen = count_visible(game_, scene_a) + count_visible(game_, scene_b); });
    g->run_before("drop", "count");
    setup_scenes(*g, { scene_a, scene_b });

    test_run_systems(*g);

    EXPECT_EQ(seen, 3u);
    expect_scene(*g, scene_a, scene_status::active, 3, 3);
    expect_scene(*g, scene_b, scene_status::unloaded, 0, 0);
}

//==============================================================================
//                        Quit
//==============================================================================

TEST_F(GameTests, QuitEndsPlayAfterTheFrame)
{
    int frames = 0;
    int later_frames = 0;
    add_watchdog(*g);
    g->register_system("quitter", [&frames](game &game_)
    {
        if (++frames == 3) game_.quit();
    });
    g->register_system("later", [&later_frames](game &) { ++later_frames; });
    g->run_before("quitter", "later");

    g->play();

    EXPECT_EQ(frames, 3);
    EXPECT_EQ(later_frames, 3);
}

TEST_F(GameTests, SecondGameStartsWithZeroDeltaTime)
{
    add_watchdog(*g);
    g->register_system("quitter", [](game &game_) { game_.quit(); });
    glfwSetTime(100.0);
    g->play();

    ASSERT_NO_FATAL_FAILURE(restart_game());
    EXPECT_EQ(delta_time(), 0.0f);

    float first_delta = -1.0f;
    add_watchdog(*g);
    g->register_system("recorder", [&first_delta](game &game_)
    {
        first_delta = delta_time();
        game_.quit();
    });
    g->play();

    EXPECT_EQ(first_delta, 0.0f);
}

TEST_F(GameTests, SecondGameStartsWithNothingPressed)
{
    GLFWwindow *window = glfwCreateWindow(320, 240, "GameTests.SecondGameStartsWithNothingPressed", nullptr, nullptr);
    ASSERT_NE(window, nullptr);
    input::internal::mouse_position_callback(window, 10.0, 20.0);
    glfwDestroyWindow(window);
    input::internal::key_callback(nullptr, GLFW_KEY_ESCAPE, 0, GLFW_PRESS, 0);
    input::internal::mouse_button_callback(nullptr, GLFW_MOUSE_BUTTON_LEFT, GLFW_PRESS, 0);
    input::internal::end_frame();

    ASSERT_NO_FATAL_FAILURE(restart_game());

    EXPECT_FALSE(input::down(input::key::escape));
    EXPECT_FALSE(input::down(input::mouse_button::left));
    EXPECT_EQ(input::mouse_position(), glm::vec2(0.0f));
    EXPECT_EQ(input::mouse_position_normalized(), glm::vec2(0.0f));
    EXPECT_EQ(input::mouse_delta(), glm::vec2(0.0f));

    input::internal::key_callback(nullptr, GLFW_KEY_ESCAPE, 0, GLFW_PRESS, 0);
    EXPECT_TRUE(input::pressed(input::key::escape));

    input::internal::key_callback(nullptr, GLFW_KEY_ESCAPE, 0, GLFW_RELEASE, 0);
}

TEST_F(GameTests, QuitBeforePlayRunsNoFrame)
{
    g_system_order.clear();
    add_watchdog(*g);
    g->register_system("first", push_order(1));

    g->quit();
    g->play();

    EXPECT_TRUE(g_system_order.empty());
}

TEST_F(GameTests, SecondPlayRejected)
{
    g_system_order.clear();
    add_watchdog(*g);
    g->register_system("first", push_order(1));
    g->quit();
    g->play();

#ifndef NDEBUG
    EXPECT_DEATH(g->play(), "already playing");
#else
    // With the close flag cleared, only the guard stops a frame
    glfwSetWindowShouldClose(glfwGetCurrentContext(), GLFW_FALSE);
    g->play();
    EXPECT_TRUE(g_system_order.empty());
#endif
}

//==============================================================================
//                        Queued Destroy
//==============================================================================

TEST_F(GameTests, QueueDestroyInsideExtract)
{
    std::vector<entity> marked;
    for (int i = 0; i < 3; ++i)
    {
        marked.push_back(g->entities().create());
        g->entities().add_component<marker>(marked.back(), marker{ i });
    }

    std::size_t visits = 0;
    std::size_t alive_later = 0;
    g->register_system<const marker>("mark", [&visits](game &game_)
    {
        for (auto [e, value] : game_.entities().extract<const marker>())
        {
            ++visits;
            game_.queue_destroy(e);
            game_.queue_destroy(e);
        }
    });
    g->register_system("check", [&](game &game_)
    {
        for (entity e : marked)
            if (game_.entities().valid(e) && game_.entities().is_active(e)) ++alive_later;
    });
    g->run_before("mark", "check");

    test_run_systems(*g);

    EXPECT_EQ(visits, 3u);
    EXPECT_EQ(alive_later, 3u);
    for (entity e : marked)
        EXPECT_FALSE(g->entities().valid(e));
}

TEST_F(GameTests, QueueDestroyFamiliesAndOldHandles)
{
    // Test 1: children go with their parent, a child unparented before the frame ends stays
    {
        const entity parent = g->entities().create();
        const entity child = g->entities().create();
        const entity leaver = g->entities().create();
        g->entities().set_parent(child, parent);
        g->entities().set_parent(leaver, parent);

        g->queue_destroy(parent);
        g->entities().remove_parent(leaver);
        test_run_systems(*g);

        EXPECT_FALSE(g->entities().valid(parent));
        EXPECT_FALSE(g->entities().valid(child));
        EXPECT_TRUE(g->entities().valid(leaver));
    }

    // Test 2: an invalid entity, and one destroyed by hand whose id is taken again
    {
        const entity gone = g->entities().create();
        g->queue_destroy(entity::invalid());
        g->queue_destroy(gone);
        g->entities().destroy(gone);
        const entity reused = g->entities().create();
        ASSERT_EQ(reused.id(), gone.id());

        test_run_systems(*g);

        EXPECT_TRUE(g->entities().valid(reused));
    }

    // Test 3: a deactivated entity stays readable until the frame ends
    {
        const entity e = g->entities().create();
        g->entities().add_component<marker>(e, marker{ 7 });
        g->queue_destroy(e);
        g->entities().deactivate(e);

        const marker *value = g->entities().get_component<marker>(e);
        ASSERT_NE(value, nullptr);
        EXPECT_EQ(value->value, 7);

        test_run_systems(*g);
        EXPECT_FALSE(g->entities().valid(e));
    }
}

//==============================================================================
//                        Camera
//==============================================================================

TEST_F(GameTests, DefaultCameraAndFallback)
{
    setup_scenes(*g, { scene_a });
    const entity fallback = g->default_camera();

    // Test 1: the default camera is global, at z = +10 and active
    {
        ASSERT_TRUE(g->entities().valid(fallback));
        EXPECT_TRUE(g->entities().is_active(fallback));
        EXPECT_EQ(g->entities().scene(fallback), nullptr);
        EXPECT_TRUE(g->entities().has_component<components::camera>(fallback));
        EXPECT_TRUE(g->entities().has_component<components::camera_matrices>(fallback));
        test_utils::expect_vec3_near(g->entities().transform(fallback)->position, { 0.0f, 0.0f, 10.0f });
        EXPECT_EQ(g->active_camera(), fallback);
    }

    // Test 2: a set camera is returned right away, until it's destroyed
    {
        const entity camera = g->entities().create();
        g->entities().add_component<components::camera>(camera);
        g->set_active_camera(camera);
        EXPECT_EQ(g->active_camera(), camera);

        g->entities().destroy(camera);
        EXPECT_EQ(g->active_camera(), fallback);
    }

    // Test 3: removing camera takes camera_matrices with it
    {
        const entity camera = g->entities().create();
        g->entities().add_component<components::camera>(camera);
        g->set_active_camera(camera);

        g->entities().remove_component<components::camera>(camera);
        EXPECT_EQ(g->active_camera(), fallback);
    }

    // Test 4: an inactive camera takes over once it's active
    {
        const entity camera = g->entities().create();
        g->entities().add_component<components::camera>(camera);
        g->entities().deactivate(camera);
        g->set_active_camera(camera);
        EXPECT_EQ(g->active_camera(), fallback);

        g->entities().activate(camera);
        EXPECT_EQ(g->active_camera(), camera);
    }

    // Test 5: a scene camera comes back with its scene and dies with it
    {
        const entity camera = g->create_entity(scene_a, components::transform{}, components::camera{});
        g->set_active_camera(camera);
        expect_in_scene(*g, camera, scene_a);

        g->deactivate_scene(scene_a);
        EXPECT_EQ(g->active_camera(), fallback);

        g->activate_scene(scene_a);
        EXPECT_EQ(g->active_camera(), camera);
        expect_in_scene(*g, camera, scene_a);

        g->unload_scene(scene_a);
        EXPECT_FALSE(g->entities().valid(camera));
        EXPECT_EQ(g->active_camera(), fallback);
    }

    // Test 6: both cameras gone
    {
        g->entities().destroy(fallback);
        EXPECT_EQ(g->active_camera(), entity::invalid());
        EXPECT_EQ(g->default_camera(), fallback);
    }

    // Test 7: the default camera parented to a scene entity dies with the scene
    {
        ASSERT_NO_FATAL_FAILURE(restart_game());
        setup_scenes(*g, { scene_a });

        g->entities().set_parent(g->default_camera(), g->scene_entities(scene_a)[0]);
        g->unload_scene(scene_a);

        EXPECT_FALSE(g->entities().valid(g->default_camera()));
        EXPECT_EQ(g->active_camera(), entity::invalid());
    }
}

TEST_F(GameTests, SetActiveCameraRejectsBadEntities)
{
    const entity camera = g->entities().create();
    g->entities().add_component<components::camera>(camera);
    g->set_active_camera(camera);
    const entity plain = g->entities().create();

#ifndef NDEBUG
    EXPECT_DEATH(g->set_active_camera(entity::invalid()), "entity is not valid");
    EXPECT_DEATH(g->set_active_camera(plain), "entity has no camera_matrices");
#else
    g->set_active_camera(entity::invalid());
    EXPECT_EQ(g->active_camera(), camera);

    g->set_active_camera(plain);
    EXPECT_EQ(g->active_camera(), camera);
#endif
}

//==============================================================================
//                        Accessors
//==============================================================================

TEST_F(GameTests, AccessorsAndSceneLayers)
{
    EXPECT_NE(g->window(), nullptr);
    EXPECT_FALSE(g->has_scene(scene_a));

    g->create_scene(scene_a, build_scene_a, 5);
    EXPECT_TRUE(g->has_scene(scene_a));
    EXPECT_EQ(g->scene_layer(scene_a), 5);

    g->set_scene_layer(scene_a, -10);
    EXPECT_EQ(g->scene_layer(scene_a), -10);

    // Layers are std::int8_t, a value out of range is clamped
    g->set_scene_layer(scene_a, 500);
    EXPECT_EQ(g->scene_layer(scene_a), 127);

    g->create_scene(scene_b, build_scene_b, -500);
    EXPECT_EQ(g->scene_layer(scene_b), -128);
}

TEST_F(GameTests, CollisionLayerTable)
{
    for (int a = 0; a < 32; ++a)
        for (int b = 0; b < 32; ++b)
            EXPECT_TRUE(g->layers_collide(a, b));

    // Test 1: a change works in both directions and touches no other pair
    {
        g->set_layers_collide(3, 31, false);
        g->set_layers_collide(5, 5, false);
        for (int a = 0; a < 32; ++a)
            for (int b = 0; b < 32; ++b)
            {
                const bool separated = (a == 3 && b == 31) || (a == 31 && b == 3) || (a == 5 && b == 5);
                EXPECT_EQ(g->layers_collide(a, b), !separated) << a << ", " << b;
            }
    }

    // Test 2: and back on, from the other direction
    {
        g->set_layers_collide(31, 3, true);
        g->set_layers_collide(5, 5, true);
        EXPECT_TRUE(g->layers_collide(3, 31));
        EXPECT_TRUE(g->layers_collide(31, 3));
        EXPECT_TRUE(g->layers_collide(5, 5));
    }
}

//==============================================================================
//                        Guarded
//==============================================================================

TEST_F(GameTests, SceneCallsGuarded)
{
    // Test 1: an unregistered scene
    {
#ifndef NDEBUG
        EXPECT_SCENE_UNREGISTERED_DEATH(g->load_scene(scene_c));
        EXPECT_SCENE_UNREGISTERED_DEATH(g->activate_scene(scene_c));
        EXPECT_SCENE_UNREGISTERED_DEATH(g->deactivate_scene(scene_c));
        EXPECT_SCENE_UNREGISTERED_DEATH(g->unload_scene(scene_c));
        EXPECT_SCENE_UNREGISTERED_DEATH((void)g->status(scene_c));
        EXPECT_DEATH((void)g->scene_entities(scene_c), "game::scene_entities\\(\\): scene is not registered");
#else
        const std::size_t before = g->entities().size();
        g->load_scene(scene_c);
        g->activate_scene(scene_c);
        g->deactivate_scene(scene_c);
        g->unload_scene(scene_c);
        EXPECT_EQ(g->status(scene_c), scene_status::unloaded);
        EXPECT_TRUE(g->scene_entities(scene_c).empty());
        EXPECT_EQ(g->entities().size(), before);
#endif
    }

    // Test 2: create_scene() with a null builder or a taken id
    {
        g->create_scene(scene_a, build_scene_a);
        g->create_scene(scene_b, build_scene_b);

#ifndef NDEBUG
        EXPECT_DEATH(g->create_scene(scene_c, nullptr), "scene builder is null");
        EXPECT_DEATH(g->create_scene(scene_a, build_scene_b), "scene is already registered");
#else
        g->create_scene(scene_c, nullptr);
        EXPECT_FALSE(g->has_scene(scene_c));
        g->create_scene(scene_a, build_scene_b);
#endif
    }

    test_prepare_to_play(*g);

    // Test 3: create_scene() during play
    {
#ifndef NDEBUG
        EXPECT_DEATH(g->create_scene(scene_c, build_scene_c), "cannot be created during game::play");
#else
        g->create_scene(scene_c, build_scene_c);
        EXPECT_FALSE(g->has_scene(scene_c));
#endif
    }

    // Test 4: calls that don't fit the scene's status
    {
        g->load_scene(scene_a);

#ifndef NDEBUG
        EXPECT_DEATH(g->load_scene(scene_a), "scene is not unloaded");
        EXPECT_DEATH(g->deactivate_scene(scene_a), "scene is not active");
        EXPECT_DEATH(g->unload_scene(scene_b), "scene is already unloaded");
#else
        g->load_scene(scene_a);
        g->deactivate_scene(scene_a);
        g->unload_scene(scene_b);
        expect_scene(*g, scene_a, scene_status::loaded, 0, 0);
        expect_scene(*g, scene_b, scene_status::unloaded, 0, 0);
#endif

        g->activate_scene(scene_a);

#ifndef NDEBUG
        EXPECT_DEATH(g->activate_scene(scene_a), "scene is not loaded or inactive");
#else
        g->activate_scene(scene_a);
        // Still 3 from the first builder, so neither the second load nor the second create_scene() did anything
        expect_scene(*g, scene_a, scene_status::active, 3, 3);
#endif
    }
}

TEST_F(GameTests, FreezeGuarded)
{
    g->create_scene(scene_a, build_scene_a);
    g->create_scene(scene_b, build_scene_b);
    g->create_scene(scene_c, build_scene_c);
    g->load_scene(scene_a);
    g->activate_scene(scene_a);

    // Test 1: before play even a queued scene isn't active
    {
#ifndef NDEBUG
        EXPECT_DEATH(g->freeze_scene(scene_a), "scene is not active");
#else
        g->freeze_scene(scene_a);
        EXPECT_FALSE(g->entities().is_scene_frozen(scene_a));
#endif
    }

    test_prepare_to_play(*g);
    g->load_scene(scene_b);
    g->activate_scene(scene_b);
    g->deactivate_scene(scene_b);
    g->load_scene(scene_c);

    // Test 2: freeze and unfreeze on an unregistered, a loaded and an inactive scene
    {
#ifndef NDEBUG
        EXPECT_SCENE_UNREGISTERED_DEATH(g->freeze_scene(unregistered));
        EXPECT_SCENE_UNREGISTERED_DEATH(g->unfreeze_scene(unregistered));
        EXPECT_SCENE_UNREGISTERED_DEATH((void)g->is_scene_frozen(unregistered));
        EXPECT_DEATH(g->freeze_scene(scene_c), "scene is not active");
        EXPECT_DEATH(g->freeze_scene(scene_b), "scene is not active");
        EXPECT_DEATH(g->unfreeze_scene(scene_c), "scene is not active");
        EXPECT_DEATH(g->unfreeze_scene(scene_b), "scene is not active");
#else
        g->freeze_scene(unregistered);
        g->freeze_scene(scene_c);
        g->freeze_scene(scene_b);
        EXPECT_FALSE(g->entities().is_scene_frozen(unregistered));
        EXPECT_FALSE(g->entities().is_scene_frozen(scene_c));
        EXPECT_FALSE(g->entities().is_scene_frozen(scene_b));
        EXPECT_FALSE(g->is_scene_frozen(unregistered));

        // A flag set through entities() on a scene that isn't active is left alone
        g->entities().set_scene_frozen(scene_c, true);
        g->unfreeze_scene(unregistered);
        g->unfreeze_scene(scene_c);
        g->unfreeze_scene(scene_b);
        EXPECT_TRUE(g->entities().is_scene_frozen(scene_c));
        EXPECT_EQ(g->status(scene_c), scene_status::loaded);
        EXPECT_EQ(g->status(scene_b), scene_status::inactive);
#endif
    }

    // Test 3: a bad id in a list
    {
        g->activate_scene(scene_b);

#ifndef NDEBUG
        EXPECT_SCENE_UNREGISTERED_DEATH((g->freeze_scenes({ scene_a, unregistered, scene_b })));
        EXPECT_SCENE_UNREGISTERED_DEATH((g->unfreeze_scenes({ scene_a, unregistered, scene_b })));
#else
        // The bad id is skipped and the rest still apply
        g->freeze_scenes({ scene_a, unregistered, scene_b });
        EXPECT_TRUE(g->is_scene_frozen(scene_a));
        EXPECT_TRUE(g->is_scene_frozen(scene_b));
        EXPECT_FALSE(g->entities().is_scene_frozen(unregistered));

        g->unfreeze_scenes({ scene_a, unregistered, scene_b });
        EXPECT_FALSE(g->is_scene_frozen(scene_a));
        EXPECT_FALSE(g->is_scene_frozen(scene_b));
#endif
    }
}

TEST_F(GameTests, SystemCallsGuarded)
{
    g_system_order.clear();
    void (*null_system)(game &) = nullptr;
    g->register_system("dup", push_order(1));

    // Test 1: bad registrations
    {
#ifndef NDEBUG
        EXPECT_DEATH(g->register_system("null", null_system), "system function is null");
        EXPECT_DEATH(g->register_system("dup", push_order(2)), "already registered");
        EXPECT_DEATH(g->register_system("", push_order(2)), "system name is empty");
        EXPECT_DEATH(g->register_system("transform_system", push_order(2)), "is reserved for the engine");
        EXPECT_DEATH(g->register_system("collision_system", push_order(2)), "is reserved for the engine");
        EXPECT_DEATH(g->register_system("camera_system", push_order(2)), "is reserved for the engine");
#else
        g->register_system("null", null_system);
        g->register_system("dup", push_order(2));
        g->register_system("", push_order(2));
        g->register_system("transform_system", push_order(2));
        g->register_system("collision_system", push_order(2));
        g->register_system("camera_system", push_order(2));
#endif
    }

    g->register_system("other", push_order(3));
    test_prepare_to_play(*g);

    // Test 2: nothing changes once play started
    {
#ifndef NDEBUG
        EXPECT_DEATH(g->register_system("late", push_order(4)), "cannot be registered during game::play");
        EXPECT_DEATH(g->run_before("other", "dup"), "cannot be added during game::play");
        EXPECT_DEATH(test_prepare_to_play(*g), "already playing");
#else
        g->register_system("late", push_order(4));
        g->run_before("other", "dup");
        test_prepare_to_play(*g);
        test_run_systems(*g);
        EXPECT_EQ(g_system_order, (std::vector<int>{ 1, 3 }));
#endif
    }
}

TEST_F(GameTests, CollisionLayersGuarded)
{
#ifndef NDEBUG
    EXPECT_DEATH(g->set_layers_collide(32, 0, false), "layer is out of range");
    EXPECT_DEATH(g->set_layers_collide(0, -1, false), "layer is out of range");
    EXPECT_DEATH((void)g->layers_collide(256, 0), "layer is out of range");
    EXPECT_DEATH((void)g->layers_collide(0, 32), "layer is out of range");
#else
    g->set_layers_collide(32, 0, false);
    g->set_layers_collide(0, -1, false);
    g->set_layers_collide(256, 0, false);
    for (int layer = 0; layer < 32; ++layer)
        EXPECT_TRUE(g->layers_collide(0, layer));
    EXPECT_FALSE(g->layers_collide(256, 0));
    EXPECT_FALSE(g->layers_collide(0, 32));
    EXPECT_FALSE(g->layers_collide(-1, 0));
#endif
}

TEST_F(GameTests, CreateEntityRequiresActiveScene)
{
    g->create_scene(scene_a, build_scene_a);
    g->create_scene(scene_b, build_scene_b);
    test_prepare_to_play(*g);
    g->load_scene(scene_a);
    g->load_scene(scene_b);
    g->activate_scene(scene_b);
    g->deactivate_scene(scene_b);

#ifndef NDEBUG
    EXPECT_DEATH(g->create_entity(unregistered), "scene is not registered");
    EXPECT_DEATH(g->create_entity(scene_a), "scene is not active");
    EXPECT_DEATH(g->create_entity(scene_b), "scene is not active");
#else
    EXPECT_EQ(g->create_entity(unregistered), entity::invalid());
    EXPECT_EQ(g->create_entity(scene_a), entity::invalid());
    EXPECT_EQ(g->create_entity(scene_b), entity::invalid());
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

TESTCOE_DESCRIBE_SUITE(GameMoveTests, "Game move tests");
class GameMoveTests : public ::testing::Test
{
};

//==============================================================================
//                        Move
//==============================================================================

TEST_F(GameMoveTests, MoveCarriesState)
{
    // Test 1: moved before play, with queued calls, systems, hints and a camera
    {
        test_utils::init_headless_gl();
        auto result = game::create("GameMoveTests.MoveCarriesState", 320, 240, colors::red());
        SKIP_IF_NO_GAME(result);

        g_system_order.clear();
        result->register_system("first", push_order(1));
        result->register_system("second", push_order(2));
        result->run_before("second", "first");
        result->create_scene(scene_a, build_scene_a);
        result->load_scene(scene_a);
        result->activate_scene(scene_a);
        const entity fallback = result->default_camera();
        const entity camera = result->entities().create();
        result->entities().add_component<components::camera>(camera);
        result->set_active_camera(camera);
        const entity queued = result->entities().create();
        result->queue_destroy(queued);
        result->set_layers_collide(1, 2, false);

        game moved(std::move(*result));
        const game &source = *result;

        EXPECT_EQ(source.window(), nullptr);
        EXPECT_EQ(moved.background_color(), colors::red());
        EXPECT_EQ(moved.default_camera(), fallback);
        EXPECT_EQ(moved.active_camera(), camera);
        EXPECT_FALSE(moved.layers_collide(1, 2));

        test_run_systems(moved);
        EXPECT_FALSE(moved.entities().valid(queued));
        expect_scene(moved, scene_a, scene_status::active, 3, 3);
        EXPECT_EQ(g_system_order, (std::vector<int>{ 2, 1 }));

        // The moved-from game has no systems left to run
        test_run_systems(*result);
        EXPECT_EQ(g_system_order, (std::vector<int>{ 2, 1 }));
    }

    // Test 2: moved during play, with a frozen scene
    {
        test_utils::init_headless_gl();
        auto result = game::create("GameMoveTests.MoveCarriesState.playing");
        SKIP_IF_NO_GAME(result);

        setup_scenes(*result, { scene_a, scene_b });
        result->freeze_scene(scene_a);

        game moved(std::move(*result));

        expect_scene(moved, scene_a, scene_status::active, 3, 0, true);
        expect_scene(moved, scene_b, scene_status::active, 1, 1);
    }
}

//==============================================================================
//                        Move Guarded
//==============================================================================

TEST_F(GameMoveTests, MovedFromGameGuarded)
{
    test_utils::init_headless_gl();
    auto result = game::create("GameMoveTests.MovedFromGameGuarded");
    SKIP_IF_NO_GAME(result);

    g_system_order.clear();
    result->create_scene(scene_a, build_scene_a);
    result->register_system("a", push_order(1));
    result->register_system("b", push_order(2));

    game moved(std::move(*result));
    game &source = *result;
    [[maybe_unused]] const game &const_source = source;

#ifndef NDEBUG
    EXPECT_DEATH((void)source.entities(), "called on a moved-from game");
    EXPECT_DEATH((void)const_source.entities(), "called on a moved-from game");
    EXPECT_DEATH((void)const_source.background_color(), "called on a moved-from game");
    EXPECT_DEATH(source.set_background_color(colors::blue()), "called on a moved-from game");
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
    EXPECT_DEATH(source.set_layers_collide(1, 2, false), "called on a moved-from game");
    EXPECT_DEATH((void)const_source.layers_collide(1, 2), "called on a moved-from game");
    EXPECT_DEATH((void)const_source.has_scene(scene_a), "called on a moved-from game");
    EXPECT_DEATH((void)const_source.is_scene_frozen(scene_a), "called on a moved-from game");
    EXPECT_DEATH((void)const_source.status(scene_a), "called on a moved-from game");
    EXPECT_DEATH((void)const_source.scene_layer(scene_a), "called on a moved-from game");
    EXPECT_DEATH((void)const_source.scene_entities(scene_a), "called on a moved-from game");
    EXPECT_DEATH((void)source.create_entity(scene_a), "called on a moved-from game");
    EXPECT_DEATH((void)const_source.default_camera(), "called on a moved-from game");
    EXPECT_DEATH((void)const_source.active_camera(), "called on a moved-from game");
    EXPECT_DEATH(source.set_active_camera(entity::invalid()), "called on a moved-from game");
    EXPECT_DEATH(source.register_system("moved", push_order(3)), "called on a moved-from game");
    EXPECT_DEATH(source.run_before("b", "a"), "called on a moved-from game");
    EXPECT_DEATH(source.queue_destroy(entity::invalid()), "called on a moved-from game");
    EXPECT_DEATH(source.play(), "called on a moved-from game");
    EXPECT_DEATH(source.quit(), "called on a moved-from game");
#else
    (void)source.entities();
    (void)const_source.entities();
    EXPECT_EQ(const_source.background_color(), colors::dark_slate_gray());

    source.set_layers_collide(1, 2, false);
    EXPECT_FALSE(const_source.layers_collide(1, 2));
    EXPECT_TRUE(moved.layers_collide(1, 2));
    source.set_background_color(colors::blue());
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

    source.register_system("moved", push_order(3));
    source.run_before("b", "a");
    source.queue_destroy(entity::invalid());
    source.play();
    source.quit();
    test_run_systems(source);
    EXPECT_TRUE(g_system_order.empty());

    test_run_systems(moved);
    EXPECT_EQ(g_system_order, (std::vector<int>{ 1, 2 }));
#endif
}
