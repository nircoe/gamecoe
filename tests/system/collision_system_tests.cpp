#include <gamecoe/component/collision_callbacks.hpp>
#include <gamecoe/component/collision_layer.hpp>
#include <gamecoe/component/shape_collider.hpp>
#include <gamecoe/component/transform.hpp>
#include <gamecoe/component/world_transform.hpp>
#include <gamecoe/core/game.hpp>
#include <gamecoe/entity/entities.hpp>
#include <gamecoe/entity/entity.hpp>
#include <gamecoe/utils/collision.hpp>
#include <gamecoe/utils/shape.hpp>
#include <support/scene_id.hpp>
#include <support/test_utils.hpp>
#include <glm/glm.hpp>
#include <gtest/gtest.h>
#include <testcoe.hpp>
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <limits>
#include <optional>
#include <random>
#include <set>
#include <source_location>
#include <string>
#include <utility>
#include <vector>

using namespace gamecoe;
using namespace test_utils;

namespace
{
    constexpr scene_id scene_a = scene_id::test_scene1;
    constexpr scene_id scene_b = scene_id::test_scene2;

    enum class event
    {
        end,
        begin,
        continuous
    };

    // The normals of the usual setup, where touching shapes sit half a unit apart on x
    constexpr float LEFT = -1.0f;
    constexpr float RIGHT = 1.0f;
    constexpr float DEPTH = 0.5f;

    struct call
    {
        event kind;
        entity self;
        entity other;
        float normal_x = 0.0f;
    };

    struct recorded
    {
        event kind;
        collision::hit hit;
    };

    std::vector<recorded> g_calls;
    std::function<void(game &, event, const collision::hit &)> g_action;

    template <event Kind>
    void record(game &g, const collision::hit &hit)
    {
        g_calls.push_back({ Kind, hit });
        if (g_action) g_action(g, Kind, hit);
    }

    constexpr components::collision_callbacks RECORD{ .on_begin = record<event::begin>,
                                                      .on_continuous = record<event::continuous>,
                                                      .on_end = record<event::end> };

    std::string describe(event kind, entity self, entity other)
    {
        constexpr std::array names{ "end", "begin", "continuous" };
        return std::format("{} {}:{} with {}:{}", names[static_cast<std::size_t>(kind)], self.id(), self.generation(),
                           other.id(), other.generation());
    }

    // The calls of a pair in the usual setup when both sides have callbacks, a on the left
    std::vector<call> both_sides(event kind, entity a, entity b)
    {
        if (kind == event::end) return { { kind, a, b }, { kind, b, a } };
        return { { kind, a, b, LEFT }, { kind, b, a, RIGHT } };
    }

    void expect_calls(const std::vector<call> &expected, std::source_location where = std::source_location::current())
    {
        const testing::ScopedTrace trace(where.file_name(), static_cast<int>(where.line()), "expect_calls");

        std::vector<std::string> actual_names;
        std::vector<std::string> expected_names;
        for (const recorded &r : g_calls)
            actual_names.push_back(describe(r.kind, r.hit.self, r.hit.other));
        for (const call &c : expected)
            expected_names.push_back(describe(c.kind, c.self, c.other));
        ASSERT_EQ(actual_names, expected_names);

        for (std::size_t i = 0; i < expected.size(); ++i)
        {
            expect_vec3_near(g_calls[i].hit.normal, { expected[i].normal_x, 0.0f, 0.0f });
            EXPECT_NEAR(g_calls[i].hit.depth, expected[i].kind == event::end ? 0.0f : DEPTH, 1e-5f);
        }
    }
} // namespace

//==============================================================================
//              CollisionSystemTests - collision system tests
//==============================================================================

TESTCOE_DESCRIBE_SUITE(CollisionSystemTests, "Collision pairs, layers and callbacks tests");
class CollisionSystemTests : public ::testing::Test
{
protected:
    std::optional<game> g;

    void SetUp() override
    {
        g_calls.clear();
        g_action = nullptr;
        init_headless_gl();
        auto result = game::create(::testing::UnitTest::GetInstance()->current_test_info()->name());
        SKIP_IF_NOT(result.has_value(), "game::create() failed - no display/GL context available");
        g.emplace(std::move(*result));
        g->set_log_level(logcoe::LogLevel::ERROR);
        g->create_scene(scene_a, build_empty_scene);
        g->create_scene(scene_b, build_empty_scene);
        for (scene_id id : { scene_a, scene_b })
        {
            g->load_scene(id);
            g->activate_scene(id);
        }
    }

    void TearDown() override { g_action = nullptr; }

    entities &ents() { return g->entities(); }

    entity spawn(float x, std::optional<scene_id> scene = std::nullopt, bool with_callbacks = true)
    {
        return spawn_shape(at(x), components::shape_collider::rectangle(), scene, with_callbacks);
    }

    entity spawn_shape(const components::transform &t,
                       components::shape_collider collider,
                       std::optional<scene_id> scene = std::nullopt,
                       bool with_callbacks = true)
    {
        const entity e = ents().create(t, scene);
        ents().add_component<components::shape_collider>(e, collider);
        if (with_callbacks) ents().add_component<components::collision_callbacks>(e, RECORD);
        return e;
    }

    void move_to(entity e, float x) { ents().transform(e)->position.x = x; }

    void frame()
    {
        g_calls.clear();
        test_run_systems(*g);
    }

    // Starts a test over with no entities, no action and both scenes active
    void reset()
    {
        g_action = nullptr;
        frame(); // scene calls only run once play started
        for (scene_id id : { scene_a, scene_b })
        {
            if (g->status(id) != scene_status::unloaded) g->unload_scene(id);
            g->load_scene(id);
            g->activate_scene(id);
        }
        ents().clear();

        // The last id freed is the first one reused, so free them from high to low to get rising ids again
        std::vector<entity> low_ids;
        for (int i = 0; i < 100; ++i)
            low_ids.push_back(ents().create());
        std::ranges::sort(low_ids, std::ranges::greater{});
        for (entity e : low_ids)
            ents().destroy(e);

        frame();
        EXPECT_TRUE(g_calls.empty());
    }
};

//==============================================================================
//                        Contacts
//==============================================================================

TEST_F(CollisionSystemTests, ContactLifecycle)
{
    // Test 1: both sides have callbacks
    {
        const entity a = spawn(0.0f);
        const entity b = spawn(0.5f);

        frame();
        expect_calls(both_sides(event::begin, a, b));
        frame();
        expect_calls(both_sides(event::continuous, a, b));
        move_to(b, 5.0f);
        frame();
        expect_calls(both_sides(event::end, a, b));
        frame();
        expect_calls({});
    }

    // Test 2: only one side has them, with the lower and then the higher id
    {
        for (bool lower : { true, false })
        {
            reset();
            const entity a = spawn(0.0f, std::nullopt, lower);
            const entity b = spawn(0.5f, std::nullopt, !lower);
            const entity self = lower ? a : b;
            const entity other = lower ? b : a;
            const float normal = lower ? LEFT : RIGHT;

            frame();
            expect_calls({ { event::begin, self, other, normal } });
            frame();
            expect_calls({ { event::continuous, self, other, normal } });
            move_to(b, 5.0f);
            frame();
            expect_calls({ { event::end, self, other } });
        }
    }

    // Test 3: callbacks added to a pair without any start with on_begin, added to a tracked one with on_continuous
    {
        reset();
        const entity a = spawn(0.0f, std::nullopt, false);
        const entity b = spawn(0.5f, std::nullopt, false);
        frame();
        expect_calls({});

        ents().add_component<components::collision_callbacks>(a, RECORD);
        frame();
        expect_calls({ { event::begin, a, b, LEFT } });

        ents().add_component<components::collision_callbacks>(b, RECORD);
        frame();
        expect_calls(both_sides(event::continuous, a, b));
    }

    // Test 4: null callbacks are skipped
    {
        reset();
        const entity a = spawn(0.0f, std::nullopt, false);
        const entity b = spawn(0.5f, std::nullopt, false);
        ents().add_component<components::collision_callbacks>(
            a, components::collision_callbacks{ .on_end = record<event::end> });
        frame();
        frame();
        expect_calls({});
        move_to(b, 5.0f);
        frame();
        expect_calls({ { event::end, a, b } });
    }
}

TEST_F(CollisionSystemTests, CallOrder)
{
    // Ids and positions run in opposite directions, so the sweep finds the pairs in another order
    const entity e0 = spawn(20.0f);
    const entity e1 = spawn(20.5f);
    const entity e2 = spawn(10.0f);
    const entity e3 = spawn(10.5f);
    const entity e4 = spawn(0.0f);
    const entity e5 = spawn(3.0f);
    frame();
    expect_calls({ { event::begin, e0, e1, LEFT },
                   { event::begin, e1, e0, RIGHT },
                   { event::begin, e2, e3, LEFT },
                   { event::begin, e3, e2, RIGHT } });

    // The continuous pair has the lowest ids and the ending one the highest, events still come first
    move_to(e3, 15.0f);
    move_to(e5, 0.5f);
    frame();
    expect_calls({ { event::end, e2, e3 },
                   { event::end, e3, e2 },
                   { event::begin, e4, e5, LEFT },
                   { event::begin, e5, e4, RIGHT },
                   { event::continuous, e0, e1, LEFT },
                   { event::continuous, e1, e0, RIGHT } });
}

TEST_F(CollisionSystemTests, ScenesAndFamilies)
{
    // Test 1: entities of two scenes collide
    {
        const entity a = spawn(0.0f, scene_a);
        const entity b = spawn(0.5f, scene_b);
        // The queued scenes start in this frame, before the systems run
        frame();
        expect_calls(both_sides(event::begin, a, b));
    }

    // Test 2: a parent and its child collide
    {
        reset();
        const entity parent = spawn(1.0f);
        const entity child = spawn(0.5f);
        ents().set_parent(child, parent);
        frame();
        expect_calls(both_sides(event::begin, parent, child));
    }

    // Test 3: 3D shapes and shapes on another z have no contact
    {
        reset();
        spawn(0.0f);
        spawn_shape(at(0.5f), components::shape_collider::box());
        spawn_shape(at(0.5f), components::shape_collider::sphere());
        spawn_shape(at(0.5f, 0.0f, 3.0f), components::shape_collider::rectangle());
        frame();
        expect_calls({});
    }
}

TEST_F(CollisionSystemTests, Layers)
{
    enum game_layer : std::uint8_t
    {
        player = 1,
        enemy = 31
    };

    const auto layer_test = [this](std::optional<std::uint8_t> a_layer, std::uint8_t b_layer)
    {
        reset();
        const entity a = spawn(0.0f);
        const entity b = spawn(0.5f);
        if (a_layer) ents().add_component<components::collision_layer>(a, *a_layer);
        ents().add_component<components::collision_layer>(b, b_layer);

        frame();
        expect_calls(both_sides(event::begin, a, b));

        // A change during play ends the contact and starts it again
        g->set_layers_collide(a_layer.value_or(0), b_layer, false);
        frame();
        expect_calls(both_sides(event::end, a, b));
        frame();
        expect_calls({});

        g->set_layers_collide(b_layer, a_layer.value_or(0), true);
        frame();
        expect_calls(both_sides(event::begin, a, b));
    };

    // Test 1: two layers from the game's own enum
    layer_test(player, enemy);

    // Test 2: a layer that doesn't collide with itself
    layer_test(enemy, enemy);

    // Test 3: no component means layer 0
    layer_test(std::nullopt, player);
}

//==============================================================================
//                        Freeze, Deactivate and Pause
//==============================================================================

TEST_F(CollisionSystemTests, Freeze)
{
    entity a = entity::invalid();
    entity b = entity::invalid();
    const auto start_frozen = [&]
    {
        reset();
        a = spawn(0.0f, scene_a);
        b = spawn(0.5f, scene_b);
        frame();
        g->freeze_scene(scene_a);
        frame();
        expect_calls({});
    };

    // Test 1: the contact goes on after the unfreeze
    {
        start_frozen();
        g->unfreeze_scene(scene_a);
        frame();
        expect_calls(both_sides(event::continuous, a, b));
    }

    // Test 2: the other side moves away
    {
        start_frozen();
        move_to(b, 5.0f);
        frame();
        expect_calls({});
        g->unfreeze_scene(scene_a);
        frame();
        expect_calls(both_sides(event::end, a, b));
    }

    // Test 3: the other side dies
    {
        start_frozen();
        ents().destroy(b);
        frame();
        expect_calls({});
        g->unfreeze_scene(scene_a);
        frame();
        expect_calls({ { event::end, a, b } });
    }

    // Test 4: an unfreeze in a callback doesn't end a contact that wasn't tested this frame
    {
        start_frozen();
        const entity c = spawn(20.0f);
        const entity d = spawn(20.5f);
        frame();
        move_to(d, 30.0f);
        g_action = [](game &game_, event, const collision::hit &) { game_.unfreeze_all(); };
        frame();
        expect_calls(both_sides(event::end, c, d));
        g_action = nullptr;
        frame();
        expect_calls(both_sides(event::continuous, a, b));
    }
}

TEST_F(CollisionSystemTests, DeactivateAndUnload)
{
    // Test 1: the survivor gets on_end, and reactivating starts a new contact for both
    {
        reset();
        const entity a = spawn(0.0f);
        const entity b = spawn(0.5f);
        frame();
        ents().deactivate(b);
        frame();
        expect_calls({ { event::end, a, b } });
        EXPECT_TRUE(ents().valid(b));
        frame();
        expect_calls({});
        ents().activate(b);
        frame();
        expect_calls(both_sides(event::begin, a, b));
    }

    // Test 2: a destroyed one, and an unloaded scene
    {
        for (bool unload : { false, true })
        {
            reset();
            const entity a = spawn(0.0f, scene_a);
            const entity b = spawn(0.5f, scene_b);
            frame();
            if (unload)
                g->unload_scene(scene_a);
            else
                ents().destroy(a);
            frame();
            expect_calls({ { event::end, b, a } });
            EXPECT_FALSE(ents().valid(g_calls[0].hit.other));
        }
    }

    // Test 3: a removed collider ends the contact for both sides
    {
        reset();
        const entity a = spawn(0.0f);
        const entity b = spawn(0.5f);
        frame();
        ents().remove_component<components::shape_collider>(a);
        frame();
        expect_calls(both_sides(event::end, a, b));
    }
}

TEST_F(CollisionSystemTests, PauseBothSides)
{
    entity a = entity::invalid();
    entity b = entity::invalid();
    const auto start_paused = [&](scene_id b_scene)
    {
        reset();
        a = spawn(0.0f, scene_a);
        b = spawn(0.5f, b_scene);
        frame();
        g->deactivate_scene(scene_a);
        if (b_scene != scene_a) g->deactivate_scene(b_scene);
        frame();
        expect_calls({});
    };
    const auto resume = [&]
    {
        for (scene_id id : { scene_a, scene_b })
            if (g->status(id) == scene_status::inactive) g->activate_scene(id);
        frame();
    };

    // Test 1: the contact goes on, in one scene and across two
    {
        for (scene_id b_scene : { scene_a, scene_b })
        {
            start_paused(b_scene);
            resume();
            expect_calls(both_sides(event::continuous, a, b));
        }
    }

    // Test 2: moved apart while paused
    {
        start_paused(scene_a);
        move_to(b, 5.0f);
        resume();
        expect_calls(both_sides(event::end, a, b));
    }

    // Test 3: one destroyed while paused
    {
        start_paused(scene_a);
        ents().destroy(a);
        frame();
        expect_calls({});
        resume();
        expect_calls({ { event::end, b, a } });
    }
}

TEST_F(CollisionSystemTests, PauseOneSide)
{
    entity active = entity::invalid();
    entity paused = entity::invalid();
    const auto start_paused = [&]
    {
        reset();
        active = spawn(0.0f, scene_a);
        paused = spawn(0.5f, scene_b);
        frame();
        g->deactivate_scene(scene_b);
        frame();
        expect_calls({ { event::end, active, paused } });
        frame();
        expect_calls({});
    };

    // Test 1: still touching after the resume
    {
        start_paused();
        g->activate_scene(scene_b);
        frame();
        expect_calls({ { event::begin, active, paused, LEFT }, { event::continuous, paused, active, RIGHT } });
        frame();
        expect_calls(both_sides(event::continuous, active, paused));
    }

    // Test 2: apart after the resume
    {
        start_paused();
        move_to(active, 5.0f);
        g->activate_scene(scene_b);
        frame();
        expect_calls({ { event::end, paused, active } });
        frame();
        expect_calls({});
    }

    // Test 3: the active side dies during the pause
    {
        start_paused();
        ents().destroy(active);
        frame();
        expect_calls({});
        g->activate_scene(scene_b);
        frame();
        expect_calls({ { event::end, paused, active } });
    }

    // Test 4: the active scene is paused later too, and the first one resumes alone
    {
        start_paused();
        g->deactivate_scene(scene_a);
        g->activate_scene(scene_b);
        frame();
        expect_calls({ { event::end, paused, active } });
        g->activate_scene(scene_a);
        frame();
        expect_calls(both_sides(event::begin, active, paused));
    }
}

//==============================================================================
//                        Changes Inside Callbacks
//==============================================================================

TEST_F(CollisionSystemTests, ChangesInCallbacks)
{
    entity a = entity::invalid();
    entity b = entity::invalid();
    const auto start = [&](std::function<void(game &, const collision::hit &)> on_first_begin)
    {
        reset();
        a = spawn(0.0f, scene_a);
        b = spawn(0.5f, scene_b);
        g_action = [action = std::move(on_first_begin), done = false](game &game_, event kind,
                                                                      const collision::hit &hit) mutable
        {
            if (kind != event::begin || std::exchange(done, true)) return;
            action(game_, hit);
        };
        frame();
    };
    // Test 1: many new colliders, they count from the next frame
    {
        start([this](game &, const collision::hit &)
        {
            for (int i = 0; i < 2000; ++i)
                spawn(100.0f + 2.0f * static_cast<float>(i));
            spawn(-0.6f);
        });
        expect_calls(both_sides(event::begin, a, b));
        frame();
        EXPECT_EQ(std::ranges::count(g_calls, event::begin, &recorded::kind), 2);
        EXPECT_EQ(std::ranges::count(g_calls, event::continuous, &recorded::kind), 2);
    }

    // Test 2: destroying itself, the other side still gets its call
    {
        start([](game &game_, const collision::hit &hit) { game_.entities().destroy(hit.self); });
        expect_calls(both_sides(event::begin, a, b));
        frame();
        expect_calls({ { event::end, b, a } });
    }

    // Test 3: destroying the other one drops its call
    {
        start([](game &game_, const collision::hit &hit) { game_.entities().destroy(hit.other); });
        expect_calls({ { event::begin, a, b, LEFT } });
        frame();
        expect_calls({ { event::end, a, b } });
    }

    // Test 4: removing components
    {
        start([](game &game_, const collision::hit &hit)
        {
            for (entity e : { hit.self, hit.other })
            {
                game_.entities().remove_component<components::collision_callbacks>(e);
                game_.entities().remove_component<components::shape_collider>(e);
            }
        });
        expect_calls(both_sides(event::begin, a, b));
        frame();
        expect_calls({});
    }

    // Test 5: deactivating the other one
    {
        start([](game &game_, const collision::hit &hit) { game_.entities().deactivate(hit.other); });
        expect_calls(both_sides(event::begin, a, b));
        frame();
        expect_calls({ { event::end, a, b } });
    }

    // Test 6: freezing a scene
    {
        start([](game &game_, const collision::hit &) { game_.freeze_scene(scene_b); });
        expect_calls(both_sides(event::begin, a, b));
        frame();
        expect_calls({});
        g->unfreeze_scene(scene_b);
        frame();
        expect_calls(both_sides(event::continuous, a, b));
    }

    // Test 7: unloading the other scene
    {
        start([](game &game_, const collision::hit &) { game_.unload_scene(scene_b); });
        expect_calls({ { event::begin, a, b, LEFT } });
        frame();
        expect_calls({ { event::end, a, b } });
    }

    // Test 8: queue_destroy() alone keeps the other calls of the frame
    {
        start([](game &game_, const collision::hit &hit) { game_.queue_destroy(hit.self); });
        expect_calls(both_sides(event::begin, a, b));
        EXPECT_FALSE(ents().valid(a));
        frame();
        expect_calls({ { event::end, b, a } });
    }
}

TEST_F(CollisionSystemTests, FrozenBeforeItsTurn)
{
    // The first pair's callback freezes the scene of the second pair
    const auto freeze_from = [](event wanted)
    {
        g_action = [wanted](game &game_, event kind, const collision::hit &)
        {
            if (kind == wanted && !game_.is_scene_frozen(scene_b)) game_.freeze_scene(scene_b);
        };
    };

    // Test 1: a new contact starts over after the unfreeze
    {
        reset();
        const entity a = spawn(0.0f, scene_a);
        const entity b = spawn(0.5f, scene_a);
        const entity c = spawn(10.0f, scene_b);
        const entity d = spawn(10.5f, scene_b);
        freeze_from(event::begin);
        frame();
        expect_calls(both_sides(event::begin, a, b));

        g_action = nullptr;
        g->unfreeze_scene(scene_b);
        frame();
        expect_calls({ { event::begin, c, d, LEFT },
                       { event::begin, d, c, RIGHT },
                       { event::continuous, a, b, LEFT },
                       { event::continuous, b, a, RIGHT } });
    }

    // Test 2: an ended contact still gets its on_end after the unfreeze
    {
        reset();
        const entity a = spawn(0.0f, scene_a);
        const entity b = spawn(0.5f, scene_a);
        const entity c = spawn(10.0f, scene_b);
        const entity d = spawn(10.5f, scene_b);
        frame();
        move_to(b, 5.0f);
        move_to(d, 15.0f);
        freeze_from(event::end);
        frame();
        expect_calls(both_sides(event::end, a, b));

        g_action = nullptr;
        g->unfreeze_scene(scene_b);
        frame();
        expect_calls(both_sides(event::end, c, d));
    }
}

TEST_F(CollisionSystemTests, ShotHitsOneEnemy)
{
    struct health
    {
        int value = 3;
    };

    // The shot touches both enemies. on_self says which side runs the damage code.
    const auto shot_test = [this](bool shot_first, bool on_self)
    {
        reset();
        entity shot = entity::invalid();
        if (shot_first) shot = spawn(0.0f);
        const entity enemy1 = spawn(0.5f);
        const entity enemy2 = spawn(-0.6f); // doesn't touch enemy1
        if (!shot_first) shot = spawn(0.0f);
        for (entity e : { enemy1, enemy2 })
            ents().add_component<health>(e);

        g_action = [&shot, on_self](game &game_, event kind, const collision::hit &hit)
        {
            if (kind != event::begin || (hit.self == shot) != on_self) return;
            const entity enemy = on_self ? hit.other : hit.self;
            --game_.entities().get_component<health>(enemy)->value;
            game_.queue_destroy(shot);
            game_.entities().deactivate(shot);
        };
        frame();

        if (shot_first)
            expect_calls(both_sides(event::begin, shot, enemy1));
        else
            expect_calls({ { event::begin, enemy1, shot, RIGHT }, { event::begin, shot, enemy1, LEFT } });
        EXPECT_EQ(ents().get_component<health>(enemy1)->value, 2);
        EXPECT_EQ(ents().get_component<health>(enemy2)->value, 3);
        EXPECT_FALSE(ents().valid(shot));

        frame();
        expect_calls({ { event::end, enemy1, shot } });
        EXPECT_FALSE(ents().valid(g_calls[0].hit.other));
    };

    for (bool shot_first : { true, false })
        for (bool on_self : { true, false })
        {
            SCOPED_TRACE(testing::Message() << "shot first " << shot_first << ", on self " << on_self);
            shot_test(shot_first, on_self);
        }
}

TEST_F(CollisionSystemTests, FirstCallbackKeepsTheSecondCall)
{
    const auto pair_test =
        [this](bool other_has_callbacks, const std::function<void(game &, const collision::hit &)> &action)
    {
        for (bool lower_acts : { true, false })
        {
            if (!lower_acts && !other_has_callbacks) continue; // the lower id always runs first

            reset();
            const entity a = spawn(0.0f, scene_a);
            const entity b = spawn(0.5f, scene_a, other_has_callbacks);
            g_action = [&action, done = false](game &game_, event, const collision::hit &hit) mutable
            {
                if (!std::exchange(done, true)) action(game_, hit);
            };
            if (!lower_acts) move_to(a, 1.0f);
            const float a_normal = lower_acts ? LEFT : RIGHT;

            frame();
            if (other_has_callbacks)
                expect_calls({ { event::begin, a, b, a_normal }, { event::begin, b, a, -a_normal } });
            else
                expect_calls({ { event::begin, a, b, a_normal } });
        }
    };

    // Test 1: freeze
    pair_test(true, [](game &game_, const collision::hit &) { game_.freeze_scene(scene_a); });

    // Test 2: pause
    pair_test(true, [](game &game_, const collision::hit &) { game_.deactivate_scene(scene_a); });

    // Test 3: the other side's callbacks removed
    pair_test(true, [](game &game_, const collision::hit &hit)
    { game_.entities().remove_component<components::collision_callbacks>(hit.other); });

    // Test 4: callbacks added to the other side count from the next turn
    pair_test(false, [](game &game_, const collision::hit &hit)
    { game_.entities().add_component<components::collision_callbacks>(hit.other, RECORD); });
    frame();
    EXPECT_EQ(g_calls.size(), 2u);
}

TEST_F(CollisionSystemTests, LaterTurnsSeeChanges)
{
    // Test 1: a callback removes its own collider, no more hits that frame
    {
        const entity a = spawn(0.0f);
        const entity b = spawn(0.5f);
        spawn(-0.6f);
        g_action = [a](game &game_, event, const collision::hit &hit)
        {
            if (hit.self == a) game_.entities().remove_component<components::shape_collider>(a);
        };
        frame();
        expect_calls(both_sides(event::begin, a, b));
        g_action = nullptr;
        frame();
        expect_calls(both_sides(event::end, a, b));
    }

    // Test 2: a side deactivated before its on_continuous, the survivor gets on_end in the next frame
    {
        reset();
        const entity a = spawn(0.0f);
        const entity b = spawn(0.5f);
        frame();
        const entity c = spawn(10.0f);
        const entity d = spawn(10.5f);
        g_action = [b](game &game_, event kind, const collision::hit &)
        {
            if (kind == event::begin) game_.entities().deactivate(b);
        };
        frame();
        expect_calls(both_sides(event::begin, c, d));
        g_action = nullptr;
        frame();
        expect_calls({ { event::end, a, b }, { event::continuous, c, d, LEFT }, { event::continuous, d, c, RIGHT } });
    }

    // Test 3: cleaning up other from on_end, alive or dead
    {
        for (bool dead : { false, true })
        {
            reset();
            const entity a = spawn(0.0f, std::nullopt);
            const entity b = spawn(0.5f, std::nullopt, false);
            frame();
            move_to(b, 5.0f);
            if (dead) ents().destroy(b);
            g_action = [](game &game_, event, const collision::hit &hit)
            {
                game_.queue_destroy(hit.other);
                if (game_.entities().valid(hit.other)) game_.entities().deactivate(hit.other);
            };
            frame();
            expect_calls({ { event::end, a, b } });
            EXPECT_FALSE(ents().valid(b));
        }
    }
}

//==============================================================================
//                        Order and Move
//==============================================================================

TEST_F(CollisionSystemTests, RunsRightAfterTransformSystem)
{
    std::vector<std::string> order;
    const entity a = spawn(5.0f);
    spawn(0.5f);
    g_action = [&order](game &, event kind, const collision::hit &)
    {
        if (kind == event::begin) order.push_back("callback");
    };

    g->register_system<const components::world_transform>("reader", [&order](game &) { order.push_back("reader"); });
    g->register_system<components::transform>("mover", [&order, a](game &game_)
    {
        order.push_back("mover");
        game_.entities().transform(a)->position.x = 0.0f;
    });

    frame();
    EXPECT_EQ(order, (std::vector<std::string>{ "mover", "callback", "callback", "reader" }));
}

TEST_F(CollisionSystemTests, HintKeepsItAfterTransformSystem)
{
    std::vector<std::string> order;
    const entity a = spawn(5.0f);
    spawn(0.5f);
    g_action = [&order](game &, event, const collision::hit &) { order.push_back("callback"); };

    g->register_system<components::transform>("mover", [&order, a](game &game_)
    {
        order.push_back("mover");
        game_.entities().transform(a)->position.x = 0.0f;
    });
    g->register_system<components::transform>("push_out", [&order](game &) { order.push_back("push_out"); });
    g->run_before("collision_system", "push_out");

    // The callbacks only run if this frame's move is already in world_transform
    frame();
    EXPECT_EQ(order, (std::vector<std::string>{ "mover", "callback", "callback", "push_out" }));
}

TEST_F(CollisionSystemTests, ColliderWriterRunsBefore)
{
    const entity a = spawn(0.0f);
    const entity b = spawn(0.5f, std::nullopt, false);
    ents().add_component<components::collision_layer>(b);
    g->set_layers_collide(0, 1, false);
    g->register_system<const components::world_transform, components::collision_layer>("layer_writer", [b](game &game_)
    {
        const bool moved = game_.entities().get_component<components::world_transform>(b)->position().x > 0.0f;
        game_.entities().get_component<components::collision_layer>(b)->layer = moved ? 1 : 0;
    });

    frame();
    expect_calls({});

    g->set_layers_collide(0, 1, true);
    frame();
    expect_calls({ { event::begin, a, b, LEFT } });
}

TEST_F(CollisionSystemTests, MoveKeepsContactsAndLayers)
{
    const entity a = spawn(0.0f);
    const entity b = spawn(0.5f);
    frame();

    game moved(std::move(*g));
    g_calls.clear();
    test_run_systems(moved);
    expect_calls(both_sides(event::continuous, a, b));

    moved.set_layers_collide(0, 0, false);
    game again(std::move(moved));
    g_calls.clear();
    test_run_systems(again);
    expect_calls(both_sides(event::end, a, b));
}

//==============================================================================
//                        Guarded
//==============================================================================

TEST_F(CollisionSystemTests, BadCollidersGuarded)
{
    constexpr float NAN_VALUE = std::numeric_limits<float>::quiet_NaN();
    constexpr float INFINITE_VALUE = std::numeric_limits<float>::infinity();

    components::transform nan_position = at(0.5f);
    nan_position.position.y = NAN_VALUE;
    components::transform nan_scale = at(0.5f);
    nan_scale.scale.x = NAN_VALUE;
    components::transform infinite_scale = at(0.5f);
    infinite_scale.scale.y = INFINITE_VALUE;
    components::transform nan_rotation = at(0.5f);
    nan_rotation.rotation.z = NAN_VALUE;

    const auto expect_skipped = [this](const components::transform &t, components::shape_collider collider,
                                       std::uint8_t layer, [[maybe_unused]] const char *message)
    {
#ifndef NDEBUG
        ents().clear();
#else
        reset();
#endif
        [[maybe_unused]] const entity a = spawn(0.0f);
        [[maybe_unused]] const entity b = spawn(0.5f);
        const entity bad = spawn_shape(t, collider);
        ents().add_component<components::collision_layer>(bad, layer);

#ifndef NDEBUG
        EXPECT_DEATH(test_run_systems(*g), message);
#else
        frame();
        expect_calls(both_sides(event::begin, a, b));
#endif
    };

    const components::shape_collider rectangle = components::shape_collider::rectangle();
    expect_skipped(at(0.5f), components::shape_collider{}, 0, "invalid shape");
    expect_skipped(at(0.5f), rectangle, 32, "collision_layer is above 31");
    expect_skipped(at(0.5f), rectangle, 40, "collision_layer is above 31");
    expect_skipped(nan_position, rectangle, 0, "not finite");
    expect_skipped(nan_scale, rectangle, 0, "not finite");
    expect_skipped(infinite_scale, rectangle, 0, "not finite");
    expect_skipped(nan_rotation, rectangle, 0, "not finite");
}

//==============================================================================
//                        Random Scenes
//==============================================================================

TEST_F(CollisionSystemTests, FindsTheSamePairsAsTestingAll)
{
    using entity_pair = std::pair<entity, entity>;

    // Every collider must have callbacks. Returns the number of pairs.
    const auto expect_same_pairs = [this](const std::vector<entity> &all)
    {
        frame();

        std::set<entity_pair> found;
        for (const recorded &r : g_calls)
            if (r.hit.self < r.hit.other) found.emplace(r.hit.self, r.hit.other);

        std::set<entity_pair> expected;
        for (std::size_t i = 0; i < all.size(); ++i)
            for (std::size_t j = i + 1; j < all.size(); ++j)
            {
                const entity a = std::min(all[i], all[j]);
                const entity b = std::max(all[i], all[j]);
                if (collision::find_contact(ents().get_component<components::shape_collider>(a)->kind,
                                            ents().get_component<components::world_transform>(a)->model_matrix,
                                            ents().get_component<components::shape_collider>(b)->kind,
                                            ents().get_component<components::world_transform>(b)->model_matrix))
                    expected.emplace(a, b);
            }

        EXPECT_EQ(found, expected);
        return expected.size();
    };

    std::mt19937 random(1234);
    const auto between = [&random](float low, float high)
    { return std::uniform_real_distribution<float>(low, high)(random); };
    const std::array shapes{ components::shape_collider::triangle(), components::shape_collider::rectangle(),
                             components::shape_collider::circle() };

    // Test 1: mixed shapes, sizes and tilts, spread on x and then on y
    {
        std::size_t total = 0;
        for (int round = 0; round < 20; ++round)
        {
            reset();
            const glm::vec2 area = round % 2 == 0 ? glm::vec2(60.0f, 10.0f) : glm::vec2(10.0f, 60.0f);
            std::vector<entity> all;
            for (std::size_t i = 0; i < 100; ++i)
            {
                components::transform t =
                    rotated_at({ between(-area.x, area.x), between(-area.y, area.y), between(-1.0f, 1.0f) },
                               between(0.0f, 360.0f), { between(-0.5f, 0.5f), between(-0.5f, 0.5f), 1.0f });
                const float size = i % 10 == 0 ? 15.0f : 2.0f;
                t.scale = { between(0.1f, size), between(0.1f, size), between(0.0f, 1.0f) };
                if (i % 3 == 0) t.scale.y = t.scale.x;
                all.push_back(spawn_shape(t, shapes[i % shapes.size()]));
            }
            total += expect_same_pairs(all);
        }
        EXPECT_GT(total, 100u);
    }

    // Test 2: neighbours that only just touch, from tiny to very large and far from the origin
    {
        std::size_t total = 0;
        for (float size : { 0.001f, 0.1f, 1.0f, 3.7f, 1000.0f, 1e6f })
        {
            for (float offset : { 0.0f, 12345.6f })
            {
                reset();
                std::vector<entity> all;
                for (int i = 0; i < 30; ++i)
                {
                    components::transform t =
                        at(offset + size * static_cast<float>(i % 6), offset + size * static_cast<float>(i / 6));
                    t.scale = glm::vec3(size, size, 1.0f);
                    // Still counts as a round circle
                    if (i % 2 == 0) t.scale.y *= 0.99995f;
                    all.push_back(spawn_shape(t, shapes[1 + static_cast<std::size_t>(i % 2)]));
                }
                total += expect_same_pairs(all);
            }
        }
        EXPECT_GT(total, 100u);
    }
}

TEST_F(CollisionSystemTests, RandomChangesInCallbacks)
{
    constexpr unsigned SEEDS = 3;

    std::mt19937 random;
    const auto roll = [&random](int count) { return std::uniform_int_distribution<int>(0, count - 1)(random); };

    std::set<std::pair<entity, entity>> open;
    std::set<std::pair<entity, entity>> called;
    const auto spawn_random = [&]
    {
        const std::array<std::optional<scene_id>, 3> scenes{ std::nullopt, scene_a, scene_b };
        std::optional<scene_id> scene = scenes[static_cast<std::size_t>(roll(3))];
        if (scene && g->status(*scene) != scene_status::active) scene = std::nullopt;
        spawn(static_cast<float>(roll(200)) * 0.5f, scene, roll(4) != 0);
    };
    const auto change = [&](entity self, entity other)
    {
        const entity target = roll(2) == 0 ? self : other;
        const scene_id scene = roll(2) == 0 ? scene_a : scene_b;
        switch (roll(12))
        {
            case 0:
                ents().destroy(target);
                break;
            case 1:
                g->queue_destroy(target);
                if (ents().valid(target)) ents().deactivate(target);
                break;
            case 2:
                if (ents().valid(target)) ents().remove_component<components::shape_collider>(target);
                break;
            case 3:
                if (g->status(scene) == scene_status::active) g->freeze_scene(scene);
                break;
            case 4:
                g->unfreeze_all();
                break;
            case 5:
                if (g->status(scene) == scene_status::active)
                    g->deactivate_scene(scene);
                else
                    g->activate_scene(scene);
                break;
            default:
                spawn_random();
                break;
        }
    };

    const auto check_and_change = [&](game &, event kind, const collision::hit &hit)
    {
        const std::pair key{ hit.self, hit.other };
        EXPECT_TRUE(ents().valid(hit.self));
        EXPECT_TRUE(called.insert(key).second) << "two calls in one frame";
        EXPECT_TRUE(kind == event::begin || open.contains(key)) << "no on_begin before this call";

        if (kind == event::end)
            open.erase(key);
        else
            open.insert(key);

        if (roll(6) == 0) change(hit.self, hit.other);
    };

    std::size_t total = 0;
    for (unsigned seed = 1; seed <= SEEDS; ++seed)
    {
        SCOPED_TRACE(testing::Message() << "seed " << seed);
        random.seed(seed);
        reset();
        open.clear();
        g_action = check_and_change;

        for (int i = 0; i < 100; ++i)
        {
            while (ents().size() < 60)
                spawn_random();
            if (ents().size() > 200) ents().clear();
            for (auto [e, t] : ents().extract<components::transform>())
                if (roll(4) == 0) t.position.x = static_cast<float>(roll(200)) * 0.5f;

            called.clear();
            frame();
            total += g_calls.size();
        }
    }
    EXPECT_GT(total, 300u);
}
