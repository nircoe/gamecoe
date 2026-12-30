#include <gamecoe/component/camera.hpp>
#include <gamecoe/component/camera_matrices.hpp>
#include <gamecoe/component/parent_child.hpp>
#include <gamecoe/component/scene_tag.hpp>
#include <gamecoe/component/transform.hpp>
#include <gamecoe/component/world_transform.hpp>
#include <gamecoe/entity/entities.hpp>
#include <support/scene_id.hpp>
#include <support/test_utils.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <gtest/gtest.h>
#include <testcoe.hpp>
#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <utility>
#include <vector>

using namespace gamecoe;
using namespace test_utils;

//==============================================================================
//                    Test Component Types
//==============================================================================

struct position
{
    float x, y, z;
};

struct velocity
{
    float dx, dy, dz;
};

namespace
{
    template <typename T>
    bool in_active_extract(entities &m, entity e)
    {
        for (auto [ent, c] : m.extract<T>())
            if (ent == e) return true;
        return false;
    }

    template <typename T>
    bool in_extract_with_frozen(entities &m, entity e)
    {
        for (auto [ent, c] : m.extract_with_frozen<T>())
            if (ent == e) return true;
        return false;
    }

    using test_utils::entities_of;
    using test_utils::sorted;

    std::array<entity, 3> make_chain(entities &m, scene_id s)
    {
        entity root = m.create({}, s);
        entity mid = m.create({}, s);
        entity leaf = m.create({}, s);
        m.set_parent(mid, root);
        m.set_parent(leaf, mid);
        return { root, mid, leaf };
    }

    template <typename T>
    std::vector<entity> pool_order(const entities &m)
    {
        std::vector<entity> order;
        m.for_each_all<T>([&order](entity e, const T &) { order.push_back(e); });
        return order;
    }

    void expect_same_pool_order(const entities &m)
    {
        EXPECT_EQ(pool_order<components::transform>(m), pool_order<components::world_transform>(m));
    }
} // namespace

//==============================================================================
//                    EntitiesTests - Entities manager tests
//==============================================================================

TESTCOE_DESCRIBE_SUITE(EntitiesTests, "Entities manager tests");
class EntitiesTests : public ::testing::Test
{
protected:
    entities mgr;
};

//==============================================================================
//                        Entity Lifecycle
//==============================================================================

TEST_F(EntitiesTests, EntityLifecycle)
{
    // Test 1: Create and validate single entity
    {
        entity e = mgr.create();

        EXPECT_TRUE(mgr.valid(e));
        EXPECT_TRUE(e != entity::invalid());
        EXPECT_EQ(mgr.size(), 1);
    }

    // Test 2: Create multiple entities
    {
        mgr.clear();

        entity e0 = mgr.create();
        entity e1 = mgr.create();
        entity e2 = mgr.create();

        EXPECT_EQ(mgr.size(), 3);
        EXPECT_TRUE(mgr.valid(e0));
        EXPECT_TRUE(mgr.valid(e1));
        EXPECT_TRUE(mgr.valid(e2));

        EXPECT_NE(e0, e1);
        EXPECT_NE(e1, e2);

        // Handles should be ordered by creation (ID-major layout)
        EXPECT_LT(e0, e1);
        EXPECT_LT(e1, e2);
    }

    // Test 3: Destroy entity
    {
        mgr.clear();
        entity e = mgr.create();
        EXPECT_EQ(mgr.size(), 1);

        mgr.destroy(e);

        EXPECT_FALSE(mgr.valid(e));
        EXPECT_EQ(mgr.size(), 0);
    }

    // Test 4: Recycle entity ID with incremented generation
    {
        mgr.clear();
        entity e0 = mgr.create();
        std::uint32_t original_id = e0.id();
        std::uint16_t original_gen = e0.generation();

        mgr.destroy(e0);

        entity e1 = mgr.create();

        EXPECT_EQ(e1.id(), original_id);
        EXPECT_EQ(e1.generation(), original_gen + 1);

        EXPECT_FALSE(mgr.valid(e0));
        EXPECT_TRUE(mgr.valid(e1));
    }

    // Test 5: Clear all entities
    {
        mgr.clear();
        entity e0 = mgr.create();
        entity e1 = mgr.create();
        entity e2 = mgr.create();

        mgr.clear();

        EXPECT_EQ(mgr.size(), 0);
        EXPECT_FALSE(mgr.valid(e0));
        EXPECT_FALSE(mgr.valid(e1));
        EXPECT_FALSE(mgr.valid(e2));
    }
}

//==============================================================================
//                         Recycle Generation Overflow
//==============================================================================

namespace
{
    // Leaves a live entity on its id's last generation. Each destroy()/create() pair gets the same
    // id back, because recycled ids are reused last in, first out.
    entity use_up_id(entities &mgr)
    {
        entity e = mgr.create();
        for (std::uint16_t gen = 0; gen < entity::MAX_GENERATIONS; ++gen)
        {
            mgr.destroy(e);
            e = mgr.create();
        }
        return e;
    }
} // namespace

TEST_F(EntitiesTests, RecycleGenerationOverflowRetiresId)
{
    mgr.clear();
    entity e = use_up_id(mgr);
    std::uint32_t id = e.id();

    mgr.destroy(e);

    // Id is permanently retired - never handed out again by a later create() call.
    for (int i = 0; i < 100; ++i)
        EXPECT_NE(mgr.create().id(), id);
}

//==============================================================================
//                        Handles Across clear()
//==============================================================================

TEST_F(EntitiesTests, ClearRejectsOldHandles)
{
    entity retired = use_up_id(mgr);
    mgr.destroy(retired);
    entity last_generation = use_up_id(mgr);
    entity live = mgr.create();
    entity inactive = mgr.create();
    mgr.deactivate(inactive);
    entity destroyed = mgr.create();
    mgr.destroy(destroyed);

    const std::array<entity, 5> old_handles{ retired, last_generation, live, inactive, destroyed };
    std::vector<entity> new_handles;

    // Test 1: old handles stay invalid after more entities than before are created
    {
        mgr.clear();
        EXPECT_EQ(mgr.size(), 0u);

        for (int i = 0; i < 10; ++i)
            new_handles.push_back(mgr.create());

        for (entity old : old_handles)
            EXPECT_FALSE(mgr.valid(old));

        for (entity e : new_handles)
        {
            EXPECT_TRUE(mgr.is_active(e));
            EXPECT_NE(e.id(), retired.id());
            EXPECT_NE(e.id(), last_generation.id());
        }
    }

    // Test 2: a second clear() keeps the handles from both rounds invalid
    {
        mgr.clear();

        for (int i = 0; i < 20; ++i)
            mgr.create();

        for (entity old : old_handles)
            EXPECT_FALSE(mgr.valid(old));

        for (entity old : new_handles)
            EXPECT_FALSE(mgr.valid(old));
    }
}

//==============================================================================
//                        Move Semantics
//==============================================================================

TEST_F(EntitiesTests, MoveConstructorResetsMovedFromCounter)
{
    entities source;
    entity e0 = source.create();
    entity e1 = source.create({}, scene_id::test_scene1);
    entity e2 = source.create();
    ASSERT_EQ(source.size(), 3u);

    source.set_scene_paused(scene_id::test_scene1, true);

    entities dest(std::move(source));

    EXPECT_EQ(dest.size(), 3u);
    EXPECT_TRUE(dest.valid(e0));
    EXPECT_TRUE(dest.valid(e1));
    EXPECT_TRUE(dest.valid(e2));

    EXPECT_FALSE(dest.is_active(e1));
    EXPECT_EQ(dest.set_scene_paused(scene_id::test_scene1, true), 0u);
    EXPECT_EQ(dest.set_scene_paused(scene_id::test_scene1, false), 1u);
    EXPECT_TRUE(dest.is_active(e1));

    EXPECT_EQ(source.size(), 0u);
    entity fresh = source.create();
    EXPECT_TRUE(source.valid(fresh));
    EXPECT_EQ(source.size(), 1u);
}

//==============================================================================
//                        const T Lookups
//==============================================================================

TEST_F(EntitiesTests, ConstComponentLookups)
{
    entity e = mgr.create();
    mgr.add_component<position>(e, position{ 1.0f, 2.0f, 3.0f });
    const entities &const_mgr = mgr;

    // Test 1: get_component() and has_component() find the pool of T
    {
        static_assert(std::is_same_v<decltype(mgr.get_component<const position>(e)), const position *>);
        static_assert(std::is_same_v<decltype(const_mgr.get_component<const position>(e)), const position *>);

        const position *expected = mgr.get_component<position>(e);
        EXPECT_TRUE(mgr.has_component<const position>(e));
        EXPECT_EQ(mgr.get_component<const position>(e), expected);
        EXPECT_EQ(const_mgr.get_component<const position>(e), expected);
    }

    // Test 2: for_each() and for_each_all() pass const T, also from a const manager
    {
        int visited = 0;
        const auto check = [&visited](entity, auto &component)
        {
            static_assert(std::is_same_v<decltype(component), const position &>);
            ++visited;
        };
        mgr.for_each<const position>(check);
        mgr.for_each_all<const position>(check);
        const_mgr.for_each<const position>(check);
        const_mgr.for_each_all<const position>(check);
        const_mgr.for_each<position>(check);
        const_mgr.for_each_all<position>(check);
        EXPECT_EQ(visited, 6);
    }
}

//==============================================================================
//                        Component Operations
//==============================================================================

TEST_F(EntitiesTests, ComponentOperations)
{
    // Test 1: Add, has, get, remove component
    {
        entity e = mgr.create();

        mgr.add_component<position>(e, position{ 1.0f, 2.0f, 3.0f });
        EXPECT_TRUE(mgr.has_component<position>(e));

        position *pos = mgr.get_component<position>(e);
        EXPECT_NE(pos, nullptr);
        EXPECT_EQ(pos->x, 1.0f);

        pos->x = 99.0f;
        EXPECT_EQ(mgr.get_component<position>(e)->x, 99.0f);

        mgr.remove_component<position>(e);
        EXPECT_FALSE(mgr.has_component<position>(e));
        EXPECT_EQ(mgr.get_component<position>(e), nullptr);

        // Entity still valid after component removal
        EXPECT_TRUE(mgr.valid(e));
    }

    // Test 2: Get component with const manager
    {
        mgr.clear();
        entity e = mgr.create();
        mgr.add_component<position>(e, position{ 5.0f, 6.0f, 7.0f });

        const entities &const_mgr = mgr;
        const position *pos = const_mgr.get_component<position>(e);

        EXPECT_NE(pos, nullptr);
        EXPECT_EQ(pos->x, 5.0f);
        static_assert(std::is_same_v<decltype(pos), const position *>);
    }

    // Test 3: Get component returns nullptr for missing/invalid
    {
        mgr.clear();
        entity e = mgr.create();
        entity invalid = entity::invalid();

        // Entity without the component
        EXPECT_EQ(mgr.get_component<position>(e), nullptr);

        // Invalid entity handle
        EXPECT_EQ(mgr.get_component<position>(invalid), nullptr);
    }
}

TEST_F(EntitiesTests, AddComponentInvalidEntityIsGuarded)
{
    entity invalid = entity::invalid();

#ifndef NDEBUG
    EXPECT_DEATH(mgr.add_component<position>(invalid, position{ 1.0f, 2.0f, 3.0f }), "entity is not valid");
#else
    EXPECT_EQ(mgr.add_component<position>(invalid, position{ 1.0f, 2.0f, 3.0f }), nullptr);
#endif
}

//==============================================================================
//                        Multi-Component Cleanup
//==============================================================================

TEST_F(EntitiesTests, DestroyRemovesAllComponents)
{
    entity e = mgr.create();

    mgr.add_component<position>(e, position{ 1.0f, 0.0f, 0.0f });
    mgr.add_component<velocity>(e, velocity{ 0.1f, 0.0f, 0.0f });

    EXPECT_TRUE(mgr.has_component<position>(e));
    EXPECT_TRUE(mgr.has_component<velocity>(e));

    mgr.destroy(e);

    EXPECT_FALSE(mgr.valid(e));
    EXPECT_FALSE(mgr.has_component<position>(e));
    EXPECT_FALSE(mgr.has_component<velocity>(e));
}

//==============================================================================
//                        Iteration
//==============================================================================

TEST_F(EntitiesTests, ForEach)
{
    for (int i = 0; i < 5; ++i)
    {
        entity e = mgr.create();
        mgr.add_component<position>(e, position{ static_cast<float>(i), 0.0f, 0.0f });
    }

    // Mutable for_each
    int count = 0;
    mgr.for_each<position>([&count]([[maybe_unused]] entity e, position &pos)
    {
        pos.x += 10.0f;
        ++count;
    });
    EXPECT_EQ(count, 5);

    // Const for_each, verify mutations persisted
    const entities &const_mgr = mgr;
    float sum = 0.0f;
    const_mgr.for_each<position>([&sum]([[maybe_unused]] entity e, const position &pos) { sum += pos.x; });
    // 0+10 + 1+10 + 2+10 + 3+10 + 4+10 = 60
    EXPECT_EQ(sum, 60.0f);
}

//==============================================================================
//                        Bulk Operations
//==============================================================================

TEST_F(EntitiesTests, BulkOperations)
{
    const std::size_t NUM_ENTITIES = 1000;

    mgr.reserve(NUM_ENTITIES);

    for (std::size_t i = 0; i < NUM_ENTITIES; ++i)
    {
        entity e = mgr.create();
        mgr.add_component<position>(e, position{ static_cast<float>(i), 0.0f, 0.0f });
        mgr.add_component<velocity>(e, velocity{ 1.0f, 0.0f, 0.0f });
    }

    int count = 0;
    mgr.for_each<position>([&count]([[maybe_unused]] entity e, position &pos)
    {
        pos.x += 1.0f;
        ++count;
    });

    EXPECT_EQ(count, NUM_ENTITIES);
    EXPECT_EQ(mgr.size(), NUM_ENTITIES);
}

//==============================================================================
//                        Capacity
//==============================================================================

TEST_F(EntitiesTests, Reserve)
{
    mgr.reserve(1000);

    // Reserve doesn't create entities
    EXPECT_EQ(mgr.size(), 0);

    // Normal creation still works after reserve
    entity e = mgr.create();
    EXPECT_TRUE(mgr.valid(e));
    EXPECT_EQ(mgr.size(), 1);
}

//==============================================================================
//                        Mandatory Transform
//==============================================================================

TEST_F(EntitiesTests, MandatoryTransform)
{
    // Test 1: Every entity has a transform immediately after create(), with default values
    {
        entity e = mgr.create();
        EXPECT_TRUE(mgr.has_component<components::transform>(e));

        components::transform *t = mgr.get_component<components::transform>(e);
        ASSERT_NE(t, nullptr);
        expect_vec3_near(t->position, glm::vec3(0.0f));
        expect_vec3_near(t->scale, glm::vec3(1.0f));
    }

    // Test 2: transform is still present after removing other components (unaffected by unrelated removes)
    {
        mgr.clear();
        entity e = mgr.create();
        mgr.add_component<position>(e, position{ 1.0f, 2.0f, 3.0f });
        mgr.remove_component<position>(e);

        EXPECT_TRUE(mgr.has_component<components::transform>(e));
    }

    // Test 3: transform cannot be added or removed via the public API (compile-time guard)
    // Uncommenting either line below must fail to compile:
    // mgr.add_component<components::transform>(e);
    // mgr.remove_component<components::transform>(e);

    // Test 3c: scene_tag cannot be added or removed via the public API (compile-time guard)
    // Uncommenting either line below must fail to compile:
    // mgr.add_component<components::scene_tag>(e, components::scene_tag{});
    // mgr.remove_component<components::scene_tag>(e);

    // Test 3b: set_component rejects transform and scene_tag too (compile-time guard)
    // Uncommenting either line below must fail to compile:
    // mgr.set_component<components::transform>(e, components::transform{});
    // mgr.set_component<components::scene_tag>(e, components::scene_tag{});

    // Test 4: transform() accessor returns the same component as get_component<transform>(), no null-check needed
    {
        mgr.clear();
        entity e = mgr.create();
        components::transform *t = mgr.transform(e);
        t->position = glm::vec3(5.0f, 0.0f, 0.0f);

        expect_vec3_near(mgr.get_component<components::transform>(e)->position, mgr.transform(e)->position);

        const entities &const_mgr = mgr;
        const components::transform *const_t = const_mgr.transform(e);
        expect_vec3_near(const_t->position, glm::vec3(5.0f, 0.0f, 0.0f));
    }
}

//==============================================================================
//                        Hierarchy (set_parent / remove_parent / remove_children)
//==============================================================================

TEST_F(EntitiesTests, Hierarchy)
{
    // Test 1: set_parent makes both sides consistent
    {
        entity parent = mgr.create();
        entity child = mgr.create();

        mgr.set_parent(child, parent);

        ASSERT_TRUE(mgr.has_component<components::parent>(child));
        EXPECT_EQ(mgr.get_component<components::parent>(child)->handle, parent);

        ASSERT_TRUE(mgr.has_component<components::children>(parent));
        const auto &handles = mgr.get_component<components::children>(parent)->handles;
        ASSERT_EQ(handles.size(), 1);
        EXPECT_EQ(handles[0], child);
    }

    // Test 2: multiple children accumulate under one parent, in order
    {
        mgr.clear();
        entity parent = mgr.create();
        entity child0 = mgr.create();
        entity child1 = mgr.create();

        mgr.set_parent(child0, parent);
        mgr.set_parent(child1, parent);

        const auto &handles = mgr.get_component<components::children>(parent)->handles;
        ASSERT_EQ(handles.size(), 2);
        EXPECT_EQ(handles[0], child0);
        EXPECT_EQ(handles[1], child1);
    }

    // Test 3: re-parenting detaches from the old parent (component removed once empty) and attaches to the new one
    {
        mgr.clear();
        entity old_parent = mgr.create();
        entity new_parent = mgr.create();
        entity child = mgr.create();

        mgr.set_parent(child, old_parent);
        mgr.set_parent(child, new_parent);

        EXPECT_EQ(mgr.get_component<components::parent>(child)->handle, new_parent);
        EXPECT_FALSE(mgr.has_component<components::children>(old_parent));

        const auto &new_handles = mgr.get_component<components::children>(new_parent)->handles;
        ASSERT_EQ(new_handles.size(), 1);
        EXPECT_EQ(new_handles[0], child);
    }

    // Test 4: repeated same-parent call is a no-op (doesn't duplicate)
    {
        mgr.clear();
        entity parent = mgr.create();
        entity child = mgr.create();

        mgr.set_parent(child, parent);
        mgr.set_parent(child, parent);

        const auto &handles = mgr.get_component<components::children>(parent)->handles;
        EXPECT_EQ(handles.size(), 1);
    }

    // Test 5: remove_parent detaches both sides; parent's children component is removed once it has no children left
    {
        mgr.clear();
        entity parent = mgr.create();
        entity child = mgr.create();
        mgr.set_parent(child, parent);

        mgr.remove_parent(child);

        EXPECT_FALSE(mgr.has_component<components::parent>(child));
        EXPECT_FALSE(mgr.has_component<components::children>(parent));
        EXPECT_TRUE(mgr.valid(child)); // child remains a valid, independent entity
    }

    // Test 6: remove_parent with multiple children only detaches the specified one; children component remains for the
    // rest
    {
        mgr.clear();
        entity parent = mgr.create();
        entity child0 = mgr.create();
        entity child1 = mgr.create();
        mgr.set_parent(child0, parent);
        mgr.set_parent(child1, parent);

        mgr.remove_parent(child0);

        EXPECT_FALSE(mgr.has_component<components::parent>(child0));
        ASSERT_TRUE(mgr.has_component<components::children>(parent));
        const auto &handles = mgr.get_component<components::children>(parent)->handles;
        ASSERT_EQ(handles.size(), 1);
        EXPECT_EQ(handles[0], child1);
    }

    // Test 7: remove_parent on an unparented entity is a silent no-op
    {
        mgr.clear();
        entity e = mgr.create();
        mgr.remove_parent(e);
        EXPECT_FALSE(mgr.has_component<components::parent>(e));
    }

    // Test 8: remove_children detaches every child (kept alive) and clears the parent's children component
    {
        mgr.clear();
        entity parent = mgr.create();
        entity child0 = mgr.create();
        entity child1 = mgr.create();
        mgr.set_parent(child0, parent);
        mgr.set_parent(child1, parent);

        mgr.remove_children(parent);

        EXPECT_FALSE(mgr.has_component<components::children>(parent));
        EXPECT_FALSE(mgr.has_component<components::parent>(child0));
        EXPECT_FALSE(mgr.has_component<components::parent>(child1));
        EXPECT_TRUE(mgr.valid(child0));
        EXPECT_TRUE(mgr.valid(child1));
    }

    // Test 9: remove_children on a childless entity is a silent no-op
    {
        mgr.clear();
        entity e = mgr.create();
        mgr.remove_children(e);
        EXPECT_FALSE(mgr.has_component<components::children>(e));
    }

    // Test 10: hierarchy components cannot be added/removed via the public API (compile-time guard)
    // Uncommenting any line below must fail to compile:
    // mgr.add_component<components::parent>(entity{}, components::parent{});
    // mgr.remove_component<components::parent>(entity{});
    // mgr.add_component<components::children>(entity{}, components::children{});
    // mgr.remove_component<components::children>(entity{});
}

//==============================================================================
//                        RemoveChildren With Grandchildren (copy-before-iterate guard)
//==============================================================================

TEST_F(EntitiesTests, RemoveChildrenWithGrandchildren)
{
    // remove_children() copies parent's children handles before iterating, specifically because
    // detaching one child can itself cascade set_active() into that child's own children -
    // mutating storage the loop would otherwise still be reading from. Every other
    // remove_children() test in this file uses flat children (no grandchildren), so none of them
    // exercise that cascade; this is the one guard that would catch the copy being reverted to a
    // reference.
    mgr.clear();
    entity parent = mgr.create();
    entity child_a = mgr.create();
    entity child_b = mgr.create();
    entity grandchild = mgr.create();
    mgr.set_parent(child_a, parent);
    mgr.set_parent(child_b, parent);
    mgr.set_parent(grandchild, child_a);

    mgr.deactivate(parent);
    mgr.deactivate(grandchild); // grandchild's own self_active is now false; child_a's stays true

    // Setup check: parent's inactivity suppresses the whole subtree, including the grandchild
    EXPECT_FALSE(mgr.is_active(child_a));
    EXPECT_FALSE(mgr.is_active(child_b));
    EXPECT_FALSE(mgr.is_active(grandchild));

    mgr.remove_children(parent);

    // Test 1: detaching child_a/child_b from parent leaves grandchild's own link untouched -
    // it's still parented to child_a, not orphaned or reparented to parent
    EXPECT_FALSE(mgr.has_component<components::children>(parent));
    EXPECT_FALSE(mgr.has_component<components::parent>(child_a));
    EXPECT_FALSE(mgr.has_component<components::parent>(child_b));
    EXPECT_TRUE(mgr.valid(child_a));
    EXPECT_TRUE(mgr.valid(child_b));
    EXPECT_TRUE(mgr.valid(grandchild));
    ASSERT_TRUE(mgr.has_component<components::parent>(grandchild));
    EXPECT_EQ(mgr.get_component<components::parent>(grandchild)->handle, child_a);

    // Test 2: each detached child's world_active recomputes from its own self_active as a new
    // parentless root; grandchild's world_active recomputes relative to child_a's new state, not
    // parent's old one, and still respects grandchild's own self_active independently
    EXPECT_TRUE(mgr.is_active(child_a));     // parentless root now - self_active alone decides
    EXPECT_TRUE(mgr.is_active(child_b));     // same
    EXPECT_FALSE(mgr.is_active(grandchild)); // follows child_a (now active), but own self_active is false
}

//==============================================================================
//                        SetParent Cycle Detection (debug-time assert)
//==============================================================================

TEST_F(EntitiesTests, SetParentCycleDetection)
{
#ifndef NDEBUG
    // Test 1: direct 2-node cycle - A is already parent of B, then set_parent(A, B) would make B a
    // parent of its own ancestor A
    {
        entity a = mgr.create();
        entity b = mgr.create();
        mgr.set_parent(b, a);

        EXPECT_DEATH(mgr.set_parent(a, b), "would create a parent/child cycle");
    }

    // Test 2: indirect 3-node cycle - A -> B -> C existing chain, then set_parent(A, C) closes the loop
    {
        entity a = mgr.create();
        entity b = mgr.create();
        entity c = mgr.create();
        mgr.set_parent(b, a);
        mgr.set_parent(c, b);

        EXPECT_DEATH(mgr.set_parent(a, c), "would create a parent/child cycle");
    }
#endif
}

//==============================================================================
//                        Destroy Cascade (destroy() with hierarchy)
//==============================================================================

TEST_F(EntitiesTests, DestroyCascade)
{
    // Test 1: destroying a childless, unparented entity still works (regression baseline)
    {
        mgr.clear();
        entity e = mgr.create();
        mgr.destroy(e);

        EXPECT_FALSE(mgr.valid(e));
        EXPECT_EQ(mgr.size(), 0);
    }

    // Test 2: destroying a parent with one child destroys the child too
    {
        mgr.clear();
        entity parent = mgr.create();
        entity child = mgr.create();
        mgr.set_parent(child, parent);

        mgr.destroy(parent);

        EXPECT_FALSE(mgr.valid(parent));
        EXPECT_FALSE(mgr.valid(child));
    }

    // Test 3: destroying a parent with multiple children destroys all of them
    {
        mgr.clear();
        entity parent = mgr.create();
        entity child0 = mgr.create();
        entity child1 = mgr.create();
        mgr.set_parent(child0, parent);
        mgr.set_parent(child1, parent);

        mgr.destroy(parent);

        EXPECT_FALSE(mgr.valid(parent));
        EXPECT_FALSE(mgr.valid(child0));
        EXPECT_FALSE(mgr.valid(child1));
    }

    // Test 4: destroying a root cascades through a multi-level hierarchy (grandchildren too)
    {
        mgr.clear();
        entity root = mgr.create();
        entity child = mgr.create();
        entity grandchild = mgr.create();
        mgr.set_parent(child, root);
        mgr.set_parent(grandchild, child);

        mgr.destroy(root);

        EXPECT_FALSE(mgr.valid(root));
        EXPECT_FALSE(mgr.valid(child));
        EXPECT_FALSE(mgr.valid(grandchild));
    }

    // Test 5: destroying a middle node detaches upward (parent stays valid, loses it from children)
    // and cascades downward (its own child is destroyed too)
    {
        mgr.clear();
        entity root = mgr.create();
        entity middle = mgr.create();
        entity leaf = mgr.create();
        mgr.set_parent(middle, root);
        mgr.set_parent(leaf, middle);

        mgr.destroy(middle);

        EXPECT_TRUE(mgr.valid(root));
        EXPECT_FALSE(mgr.valid(middle));
        EXPECT_FALSE(mgr.valid(leaf));

        // root's children component should no longer exist - middle was root's only child
        EXPECT_FALSE(mgr.has_component<components::children>(root));
    }
}

//==============================================================================
//                        Destroy vs. Active/Inactive Partition
//==============================================================================

TEST_F(EntitiesTests, DestroyKeepsActivePartitionIntact)
{
    // Test 1: destroying an ACTIVE entity leaves the active/inactive partition consistent
    // across every pool - survivors' active-state and payloads are untouched by the swap-and-pop
    {
        mgr.clear();
        std::vector<entity> es;
        for (int i = 0; i < 6; ++i)
        {
            entity e = mgr.create();
            mgr.add_component<position>(e, position{ static_cast<float>(i), 0.0f, 0.0f });
            mgr.add_component<velocity>(e, velocity{ static_cast<float>(i) * 0.1f, 0.0f, 0.0f });
            es.push_back(e);
        }

        mgr.deactivate(es[1]);
        mgr.deactivate(es[3]);

        entity destroyed = es[0]; // still active
        mgr.destroy(destroyed);

        EXPECT_FALSE(mgr.valid(destroyed));

        std::vector<entity> active_found;
        for (auto [e, pos, vel] : mgr.extract<position, velocity>())
            active_found.push_back(e);

        EXPECT_EQ(active_found.size(), 3u); // es[2], es[4], es[5]
        EXPECT_TRUE(test_utils::has(active_found, es[2]));
        EXPECT_TRUE(test_utils::has(active_found, es[4]));
        EXPECT_TRUE(test_utils::has(active_found, es[5]));

        EXPECT_FALSE(mgr.is_active(es[1]));
        EXPECT_TRUE(mgr.is_active(es[2]));
        EXPECT_FALSE(mgr.is_active(es[3]));
        EXPECT_TRUE(mgr.is_active(es[4]));
        EXPECT_TRUE(mgr.is_active(es[5]));

        for (int i = 1; i < 6; ++i)
        {
            position *pos = mgr.get_component<position>(es[i]);
            velocity *vel = mgr.get_component<velocity>(es[i]);
            ASSERT_NE(pos, nullptr);
            ASSERT_NE(vel, nullptr);
            EXPECT_EQ(pos->x, static_cast<float>(i));
            EXPECT_EQ(vel->dx, static_cast<float>(i) * 0.1f);
        }
    }

    // Test 2: destroying an INACTIVE entity doesn't change the active survivor count, and
    // everyone else's active-state/payload stays intact
    {
        mgr.clear();
        std::vector<entity> es;
        for (int i = 0; i < 6; ++i)
        {
            entity e = mgr.create();
            mgr.add_component<position>(e, position{ static_cast<float>(i), 0.0f, 0.0f });
            mgr.add_component<velocity>(e, velocity{ static_cast<float>(i) * 0.1f, 0.0f, 0.0f });
            es.push_back(e);
        }

        mgr.deactivate(es[1]);
        mgr.deactivate(es[3]);

        entity destroyed = es[1]; // inactive
        mgr.destroy(destroyed);

        EXPECT_FALSE(mgr.valid(destroyed));

        std::vector<entity> active_found;
        for (auto [e, pos, vel] : mgr.extract<position, velocity>())
            active_found.push_back(e);

        // Active survivor count unchanged from before the destroy: es[0], es[2], es[4], es[5]
        EXPECT_EQ(active_found.size(), 4u);
        EXPECT_TRUE(test_utils::has(active_found, es[0]));
        EXPECT_TRUE(test_utils::has(active_found, es[2]));
        EXPECT_TRUE(test_utils::has(active_found, es[4]));
        EXPECT_TRUE(test_utils::has(active_found, es[5]));

        EXPECT_TRUE(mgr.is_active(es[0]));
        EXPECT_TRUE(mgr.is_active(es[2]));
        EXPECT_FALSE(mgr.is_active(es[3]));
        EXPECT_TRUE(mgr.is_active(es[4]));
        EXPECT_TRUE(mgr.is_active(es[5]));

        for (int i : { 0, 2, 3, 4, 5 })
        {
            position *pos = mgr.get_component<position>(es[i]);
            velocity *vel = mgr.get_component<velocity>(es[i]);
            ASSERT_NE(pos, nullptr);
            ASSERT_NE(vel, nullptr);
            EXPECT_EQ(pos->x, static_cast<float>(i));
            EXPECT_EQ(vel->dx, static_cast<float>(i) * 0.1f);
        }
    }

    // Test 3: destroying a parent with mixed active/inactive children exercises the cascade
    // worklist against the partition-aware erase; entities outside the destroyed subtree
    // are not silently deactivated or corrupted
    {
        mgr.clear();

        entity other_active = mgr.create();
        mgr.add_component<position>(other_active, position{ 10.0f, 0.0f, 0.0f });

        entity other_inactive = mgr.create();
        mgr.add_component<position>(other_inactive, position{ 20.0f, 0.0f, 0.0f });
        mgr.deactivate(other_inactive);

        entity parent = mgr.create();
        mgr.add_component<position>(parent, position{ 30.0f, 0.0f, 0.0f });

        entity child_active = mgr.create();
        mgr.add_component<position>(child_active, position{ 31.0f, 0.0f, 0.0f });
        mgr.set_parent(child_active, parent);

        entity child_inactive = mgr.create();
        mgr.add_component<position>(child_inactive, position{ 32.0f, 0.0f, 0.0f });
        mgr.set_parent(child_inactive, parent);
        mgr.deactivate(child_inactive);

        mgr.destroy(parent);

        EXPECT_FALSE(mgr.valid(parent));
        EXPECT_FALSE(mgr.valid(child_active));
        EXPECT_FALSE(mgr.valid(child_inactive));

        // Entities outside the destroyed subtree keep their own active-state and payload
        EXPECT_TRUE(mgr.valid(other_active));
        EXPECT_TRUE(mgr.valid(other_inactive));
        EXPECT_TRUE(mgr.is_active(other_active));
        EXPECT_FALSE(mgr.is_active(other_inactive));
        EXPECT_EQ(mgr.get_component<position>(other_active)->x, 10.0f);
        EXPECT_EQ(mgr.get_component<position>(other_inactive)->x, 20.0f);

        std::vector<entity> active_found;
        for (auto [e, pos] : mgr.extract<position>())
            active_found.push_back(e);

        EXPECT_EQ(active_found.size(), 1u); // only other_active survives in the active partition
        EXPECT_TRUE(test_utils::has(active_found, other_active));
    }
}

//==============================================================================
//                        Activate / Deactivate
//==============================================================================

TEST_F(EntitiesTests, ActivateDeactivate)
{
    entity e = mgr.create();
    mgr.add_component<position>(e, position{ 1.0f, 2.0f, 3.0f });
    mgr.add_component<velocity>(e, velocity{ 0.1f, 0.2f, 0.3f });

    // Test 1: deactivate() removes the entity from extract<>() iteration but leaves its
    // components in place, still reachable via has_component()/get_component()
    {
        mgr.deactivate(e);

        bool found = false;
        for (auto [ent, pos, vel] : mgr.extract<position, velocity>())
            if (ent == e) found = true;
        EXPECT_FALSE(found);

        EXPECT_TRUE(mgr.has_component<position>(e));
        EXPECT_TRUE(mgr.has_component<velocity>(e));
        ASSERT_NE(mgr.get_component<position>(e), nullptr);
        ASSERT_NE(mgr.get_component<velocity>(e), nullptr);
        EXPECT_EQ(mgr.get_component<position>(e)->x, 1.0f);
        EXPECT_EQ(mgr.get_component<velocity>(e)->dx, 0.1f);
    }

    // Test 2: activate() on the same entity restores it to extract<>() iteration, payload intact
    {
        mgr.activate(e);

        bool found = false;
        for (auto [ent, pos, vel] : mgr.extract<position, velocity>())
            if (ent == e) found = true;
        EXPECT_TRUE(found);

        EXPECT_EQ(mgr.get_component<position>(e)->x, 1.0f);
        EXPECT_EQ(mgr.get_component<velocity>(e)->dx, 0.1f);
    }

    // Test 3: a fresh entity is active by default at create(); is_active() tracks state at
    // each transition, not just the final state
    {
        mgr.clear();
        entity fresh = mgr.create();

        EXPECT_TRUE(mgr.is_active(fresh));

        mgr.deactivate(fresh);
        EXPECT_FALSE(mgr.is_active(fresh));

        mgr.activate(fresh);
        EXPECT_TRUE(mgr.is_active(fresh));
    }
}

//==============================================================================
//                        Self-Active vs. World-Active Cascade
//==============================================================================

TEST_F(EntitiesTests, SelfActiveCascade)
{
    // Test 1: reactivating a parent must restore each descendant to its OWN self_active
    // state, not force every descendant active (independently-toggled siblings)
    {
        mgr.clear();
        entity player = mgr.create();
        entity gun = mgr.create();
        entity dagger = mgr.create();
        entity stick = mgr.create();
        mgr.set_parent(gun, player);
        mgr.set_parent(dagger, player);
        mgr.set_parent(stick, player);

        // Only dagger/stick are explicitly deactivated - this touches only their own
        // self_active, gun's self_active stays true
        mgr.deactivate(dagger);
        mgr.deactivate(stick);

        EXPECT_TRUE(mgr.is_active(gun));
        EXPECT_FALSE(mgr.is_active(dagger));
        EXPECT_FALSE(mgr.is_active(stick));

        // Deactivating the shared ancestor forces every descendant's world_active false,
        // regardless of their own self_active
        mgr.deactivate(player);

        EXPECT_FALSE(mgr.is_active(gun));
        EXPECT_FALSE(mgr.is_active(dagger));
        EXPECT_FALSE(mgr.is_active(stick));

        mgr.activate(player);

        // Regression guard: reactivating player must NOT force dagger/stick active too -
        // each descendant is restored to its own self_active state
        EXPECT_TRUE(mgr.is_active(gun));
        EXPECT_FALSE(mgr.is_active(dagger));
        EXPECT_FALSE(mgr.is_active(stick));
    }

    // Test 2: deactivate() cascades to every one of the entity's pools, not just some
    {
        mgr.clear();
        entity e = mgr.create({}, scene_id{});
        mgr.add_component<position>(e, position{ 1.0f, 2.0f, 3.0f });
        mgr.add_component<velocity>(e, velocity{ 0.1f, 0.2f, 0.3f });

        mgr.deactivate(e);

        EXPECT_FALSE(mgr.is_active(e));

        bool found_position = false;
        for (auto [ent, pos] : mgr.extract<position>())
            if (ent == e) found_position = true;
        EXPECT_FALSE(found_position);

        bool found_velocity = false;
        for (auto [ent, vel] : mgr.extract<velocity>())
            if (ent == e) found_velocity = true;
        EXPECT_FALSE(found_velocity);

        bool found_scene_tag = false;
        for (auto [ent, tag] : mgr.extract<const components::scene_tag>())
            if (ent == e) found_scene_tag = true;
        EXPECT_FALSE(found_scene_tag);
    }

    // Test 3: multi-level chain - a self-inactive intermediate/leaf node stays inactive through
    // an ancestor's deactivate()/activate() cycle, at depth 2 (not just direct children)
    {
        mgr.clear();
        entity player = mgr.create();
        entity backpack = mgr.create();
        entity potion = mgr.create();
        mgr.set_parent(backpack, player);
        mgr.set_parent(potion, backpack);

        // Only potion is explicitly deactivated - backpack's self_active stays true (default)
        mgr.deactivate(potion);

        mgr.deactivate(player);
        EXPECT_FALSE(mgr.is_active(backpack));
        EXPECT_FALSE(mgr.is_active(potion));

        mgr.activate(player);

        // backpack's self_active was never touched, so it comes back active with player
        EXPECT_TRUE(mgr.is_active(backpack));
        // potion's own self_active is still false - stays inactive through the whole cycle
        EXPECT_FALSE(mgr.is_active(potion));
    }

    // Test 4: activate() on an already self-active entity is a no-op - no crash, no corruption
    {
        mgr.clear();
        entity e = mgr.create();
        mgr.add_component<position>(e, position{ 4.0f, 5.0f, 6.0f });

        EXPECT_TRUE(mgr.is_active(e));

        mgr.activate(e);

        EXPECT_TRUE(mgr.is_active(e));

        bool found = false;
        for (auto [ent, pos] : mgr.extract<position>())
            if (ent == e) found = true;
        EXPECT_TRUE(found);
        EXPECT_EQ(mgr.get_component<position>(e)->x, 4.0f);
    }
}

//==============================================================================
//                        Reparent Recomputes World-Active
//==============================================================================

TEST_F(EntitiesTests, ReparentRecomputesWorldActive)
{
    // Test 1: set_parent onto an inactive parent forces the child inactive purely from the
    // ancestor-chain change - child's own self_active is never touched. Re-parenting again onto
    // an active parent restores it, again with no explicit activate()/deactivate() call on the
    // child anywhere in this block
    {
        mgr.clear();
        entity child = mgr.create();
        EXPECT_TRUE(mgr.is_active(child));

        entity inactive_parent = mgr.create();
        mgr.deactivate(inactive_parent);

        mgr.set_parent(child, inactive_parent);
        EXPECT_FALSE(mgr.is_active(child));

        entity active_parent = mgr.create();
        mgr.set_parent(child, active_parent);
        EXPECT_TRUE(mgr.is_active(child));
    }

    // Test 2: remove_parent from an inactive parent restores world_active from the child's own
    // self_active alone, now that it's a parentless root - no explicit activate() call
    {
        mgr.clear();
        entity parent = mgr.create();
        mgr.deactivate(parent);

        entity child = mgr.create();
        mgr.set_parent(child, parent);
        // child's own self_active is still true (never explicitly deactivated), but the
        // inactive parent suppresses it
        EXPECT_FALSE(mgr.is_active(child));

        mgr.remove_parent(child);
        EXPECT_TRUE(mgr.is_active(child));
    }

    // Test 3: remove_children recomputes each detached child independently from its own
    // self_active, not a blanket reactivation of every former child
    {
        mgr.clear();
        entity parent = mgr.create();
        mgr.deactivate(parent);

        entity child_a = mgr.create();
        entity child_b = mgr.create();
        mgr.set_parent(child_a, parent);
        mgr.set_parent(child_b, parent);
        mgr.deactivate(child_b); // child_b's own self_active is now false; child_a's stays true

        // Setup check: parent's inactivity suppresses both, regardless of their own self_active
        EXPECT_FALSE(mgr.is_active(child_a));
        EXPECT_FALSE(mgr.is_active(child_b));

        mgr.remove_children(parent);

        EXPECT_TRUE(mgr.is_active(child_a));  // parentless root now - self_active alone decides
        EXPECT_FALSE(mgr.is_active(child_b)); // still parentless, but its own self_active is false
    }

    // Test 4: reparenting between two inactive parents must never pass through an active intermediate
    // state. set_parent() detaches the old link via the private unlink_parent() helper, not the public
    // remove_parent(), so the child is never treated as a parentless root mid-call (its self_active is
    // true, so it would be momentarily active). It is recomputed once at the end. This test only sees
    // before/after state, but it still guards against routing through remove_parent()'s own recompute.
    {
        mgr.clear();
        entity old_parent = mgr.create();
        entity new_parent = mgr.create();
        mgr.deactivate(old_parent);
        mgr.deactivate(new_parent);

        entity child = mgr.create();
        mgr.set_parent(child, old_parent);
        EXPECT_FALSE(mgr.is_active(child));

        mgr.set_parent(child, new_parent);
        EXPECT_FALSE(mgr.is_active(child));
    }
}

//==============================================================================
//                        Create With Scene
//==============================================================================

TEST_F(EntitiesTests, CreateWithScene)
{
    // Test 1: a scene passed to create() is stamped as the scene_tag, no scene means a global entity
    {
        mgr.clear();
        entity scoped = mgr.create({}, scene_id::test_scene1);
        entity global = mgr.create();

        ASSERT_NE(mgr.scene(scoped), nullptr);
        EXPECT_EQ(mgr.scene(scoped)->id, scene_id::test_scene1);
        EXPECT_TRUE(mgr.is_active(scoped));
        EXPECT_EQ(mgr.scene(global), nullptr);
    }

    // Test 2: an entity created into a paused scene starts inactive in every pool
    {
        mgr.clear();
        entity before = mgr.create({}, scene_id::test_scene1);
        ASSERT_EQ(mgr.set_scene_paused(scene_id::test_scene1, true), 1u);

        components::transform t;
        t.position = glm::vec3(1.0f, 2.0f, 3.0f);
        entity during = mgr.create(t, scene_id::test_scene1);

        EXPECT_FALSE(mgr.is_active(during));
        ASSERT_NE(mgr.scene(during), nullptr);
        EXPECT_EQ(mgr.scene(during)->id, scene_id::test_scene1);
        expect_vec3_near(mgr.transform(during)->position, glm::vec3(1.0f, 2.0f, 3.0f));

        EXPECT_FALSE(in_active_extract<components::transform>(mgr, during));

        bool in_active_tags = false, in_all_tags = false;
        mgr.for_each<components::scene_tag>([&](entity e, const components::scene_tag &)
        {
            if (e == during) in_active_tags = true;
        });
        mgr.for_each_all<components::scene_tag>([&](entity e, const components::scene_tag &)
        {
            if (e == during) in_all_tags = true;
        });
        EXPECT_FALSE(in_active_tags);
        EXPECT_TRUE(in_all_tags);

        EXPECT_EQ(mgr.set_scene_paused(scene_id::test_scene1, false), 2u);
        EXPECT_TRUE(mgr.is_active(before));
        EXPECT_TRUE(mgr.is_active(during));
    }

    // Test 3: global entities and another scene's entities stay active while a scene is paused
    {
        mgr.clear();
        ASSERT_EQ(mgr.set_scene_paused(scene_id::test_scene1, true), 0u);

        entity global = mgr.create();
        entity other = mgr.create({}, scene_id::test_scene2);
        entity paused = mgr.create({}, scene_id::test_scene1);

        EXPECT_TRUE(mgr.is_active(global));
        EXPECT_TRUE(mgr.is_active(other));
        EXPECT_FALSE(mgr.is_active(paused));
    }

    // Test 4: a recycled id doesn't carry over the old entity's scene or deactivate() state
    {
        mgr.clear();
        entity e = mgr.create({}, scene_id::test_scene1);
        ASSERT_EQ(mgr.set_scene_paused(scene_id::test_scene1, true), 1u);
        mgr.destroy(e);

        entity e2 = mgr.create();
        ASSERT_EQ(e2.id(), e.id());
        EXPECT_NE(e2.generation(), e.generation());
        EXPECT_TRUE(mgr.is_active(e2));
        EXPECT_EQ(mgr.scene(e2), nullptr);

        mgr.clear();
        entity e3 = mgr.create();
        mgr.deactivate(e3);
        mgr.destroy(e3);

        ASSERT_EQ(mgr.set_scene_paused(scene_id::test_scene1, true), 0u);
        entity e4 = mgr.create({}, scene_id::test_scene1);
        ASSERT_EQ(e4.id(), e3.id());
        EXPECT_NE(e4.generation(), e3.generation());
        EXPECT_FALSE(mgr.is_active(e4));
        ASSERT_NE(mgr.scene(e4), nullptr);

        ASSERT_EQ(mgr.set_scene_paused(scene_id::test_scene1, false), 1u);
        EXPECT_TRUE(mgr.is_active(e4));
    }
}

//==============================================================================
//                Scene Getter Invalid Entity
//==============================================================================

#ifndef NDEBUG
TEST_F(EntitiesTests, SceneGetterInvalidEntityIsGuarded)
{
    mgr.clear();
    entity e = mgr.create({}, scene_id::test_scene1);
    mgr.destroy(e);

    EXPECT_DEATH((void)mgr.scene(e), "entities::scene\\(\\): entity is not valid");
}
#else
TEST_F(EntitiesTests, SceneGetterInvalidEntityReturnsNull)
{
    mgr.clear();
    entity e = mgr.create({}, scene_id::test_scene1);
    mgr.destroy(e);

    EXPECT_EQ(mgr.scene(e), nullptr);
}
#endif

//==============================================================================
//                        SetParent Scene Adoption
//==============================================================================

TEST_F(EntitiesTests, SetParentAdoptsSubtreeScene)
{
    // Test 1: reparenting a multi-level subtree re-tags every level to the new parent's scene,
    // and leaves everything outside the moved subtree untouched
    {
        mgr.clear();
        entity old_parent = mgr.create({}, scene_id::test_scene2);
        entity root = mgr.create({}, scene_id::test_scene2);
        entity mid = mgr.create({}, scene_id::test_scene2);
        entity leaf = mgr.create({}, scene_id::test_scene2);
        entity other_child = mgr.create({}, scene_id::test_scene2);
        entity new_parent = mgr.create({}, scene_id::test_scene1);

        mgr.set_parent(mid, root);
        mgr.set_parent(root, old_parent);
        mgr.set_parent(leaf, mid);
        mgr.set_parent(other_child, old_parent);

        mgr.set_parent(root, new_parent);

        EXPECT_EQ(mgr.get_component<components::scene_tag>(root)->id, scene_id::test_scene1);
        EXPECT_EQ(mgr.get_component<components::scene_tag>(mid)->id, scene_id::test_scene1);
        EXPECT_EQ(mgr.get_component<components::scene_tag>(leaf)->id, scene_id::test_scene1);
        EXPECT_EQ(mgr.get_component<components::scene_tag>(old_parent)->id, scene_id::test_scene2);
        EXPECT_EQ(mgr.get_component<components::scene_tag>(other_child)->id, scene_id::test_scene2);
        EXPECT_EQ(mgr.get_component<components::scene_tag>(new_parent)->id, scene_id::test_scene1);
    }

    // Test 2: reparenting under a global (untagged) parent strips the tag from the whole
    // subtree, without breaking the hierarchy links themselves
    {
        mgr.clear();
        entity root = mgr.create({}, scene_id::test_scene1);
        entity mid = mgr.create({}, scene_id::test_scene1);
        entity leaf = mgr.create({}, scene_id::test_scene1);
        entity global_parent = mgr.create();

        mgr.set_parent(mid, root);
        mgr.set_parent(leaf, mid);

        mgr.set_parent(root, global_parent);

        EXPECT_FALSE(mgr.has_component<components::scene_tag>(root));
        EXPECT_FALSE(mgr.has_component<components::scene_tag>(mid));
        EXPECT_FALSE(mgr.has_component<components::scene_tag>(leaf));
        EXPECT_FALSE(mgr.has_component<components::scene_tag>(global_parent));

        EXPECT_EQ(mgr.get_component<components::parent>(leaf)->handle, mid);
    }

    // Test 3: adopting a global subtree into a scene tags every level, and an inactive
    // descendant's new tag lands in the inactive partition (visible via for_each_all() only)
    {
        mgr.clear();
        entity root = mgr.create();
        entity mid = mgr.create();
        entity leaf = mgr.create();
        entity new_parent = mgr.create({}, scene_id::test_scene1);

        mgr.set_parent(mid, root);
        mgr.set_parent(leaf, mid);
        mgr.deactivate(leaf);

        mgr.set_parent(root, new_parent);

        EXPECT_EQ(mgr.get_component<components::scene_tag>(root)->id, scene_id::test_scene1);
        EXPECT_EQ(mgr.get_component<components::scene_tag>(mid)->id, scene_id::test_scene1);
        EXPECT_EQ(mgr.get_component<components::scene_tag>(leaf)->id, scene_id::test_scene1);
        EXPECT_FALSE(mgr.is_active(leaf));

        bool active_found_root = false, active_found_mid = false, active_found_leaf = false;
        mgr.for_each<components::scene_tag>([&](entity e, const components::scene_tag &)
        {
            if (e == root) active_found_root = true;
            if (e == mid) active_found_mid = true;
            if (e == leaf) active_found_leaf = true;
        });
        EXPECT_TRUE(active_found_root);
        EXPECT_TRUE(active_found_mid);
        EXPECT_FALSE(active_found_leaf);

        bool all_found_root = false, all_found_mid = false, all_found_leaf = false;
        mgr.for_each_all<components::scene_tag>([&](entity e, const components::scene_tag &)
        {
            if (e == root) all_found_root = true;
            if (e == mid) all_found_mid = true;
            if (e == leaf) all_found_leaf = true;
        });
        EXPECT_TRUE(all_found_root);
        EXPECT_TRUE(all_found_mid);
        EXPECT_TRUE(all_found_leaf);
    }
}

//==============================================================================
//                        Scene Pause
//==============================================================================

TEST_F(EntitiesTests, ScenePause)
{
    // Test 1: pausing deactivates every pool of the scene's entities, resuming restores them
    {
        mgr.clear();
        entity e = mgr.create({}, scene_id::test_scene1);
        mgr.add_component<position>(e, position{ 1.0f, 2.0f, 3.0f });

        EXPECT_EQ(mgr.set_scene_paused(scene_id::test_scene1, true), 1u);

        EXPECT_FALSE(mgr.is_active(e));
        EXPECT_FALSE(in_active_extract<position>(mgr, e));

        EXPECT_EQ(mgr.set_scene_paused(scene_id::test_scene1, false), 1u);

        EXPECT_TRUE(mgr.is_active(e));
        bool found = false;
        for (auto [ent, pos] : mgr.extract<position>())
            if (ent == e)
            {
                found = true;
                EXPECT_FLOAT_EQ(pos.x, 1.0f);
                EXPECT_FLOAT_EQ(pos.y, 2.0f);
                EXPECT_FLOAT_EQ(pos.z, 3.0f);
            }
        EXPECT_TRUE(found);
    }

    // Test 2: the pause and self_active are independent of each other
    {
        mgr.clear();

        entity a = mgr.create({}, scene_id::test_scene1);
        mgr.deactivate(a);
        mgr.set_scene_paused(scene_id::test_scene1, true);
        mgr.set_scene_paused(scene_id::test_scene1, false);
        EXPECT_FALSE(mgr.is_active(a));
        mgr.activate(a);
        EXPECT_TRUE(mgr.is_active(a));

        mgr.clear();

        entity b = mgr.create({}, scene_id::test_scene1);
        mgr.deactivate(b);
        mgr.set_scene_paused(scene_id::test_scene1, true);
        mgr.activate(b);
        EXPECT_FALSE(mgr.is_active(b));
        mgr.set_scene_paused(scene_id::test_scene1, false);
        EXPECT_TRUE(mgr.is_active(b));

        mgr.clear();

        entity c = mgr.create({}, scene_id::test_scene1);
        mgr.set_scene_paused(scene_id::test_scene1, true);
        mgr.deactivate(c);
        mgr.set_scene_paused(scene_id::test_scene1, false);
        EXPECT_FALSE(mgr.is_active(c));
    }

    // Test 3: in a paused scene, deactivating and reactivating a parent leaves it and its child inactive
    {
        mgr.clear();
        entity p = mgr.create({}, scene_id::test_scene1);
        entity c = mgr.create();
        mgr.set_parent(c, p);

        mgr.set_scene_paused(scene_id::test_scene1, true);
        EXPECT_FALSE(mgr.is_active(c));

        mgr.deactivate(p);
        mgr.activate(p);

        EXPECT_FALSE(mgr.is_active(p));
        EXPECT_FALSE(mgr.is_active(c));

        mgr.set_scene_paused(scene_id::test_scene1, false);
        EXPECT_TRUE(mgr.is_active(p));
        EXPECT_TRUE(mgr.is_active(c));
    }

    // Test 4: the order the scene walk visits a hierarchy in doesn't matter
    {
        mgr.clear();
        entity p1 = mgr.create({}, scene_id::test_scene1);
        entity c1 = mgr.create({}, scene_id::test_scene1);
        entity g1 = mgr.create({}, scene_id::test_scene1);
        entity g2 = mgr.create({}, scene_id::test_scene1);
        entity c2 = mgr.create({}, scene_id::test_scene1);
        entity p2 = mgr.create({}, scene_id::test_scene1);
        mgr.add_component<position>(g1, position{ 1.0f, 0.0f, 0.0f });
        mgr.add_component<position>(g2, position{ 2.0f, 0.0f, 0.0f });

        mgr.set_parent(c1, p1);
        mgr.set_parent(g1, c1);
        mgr.set_parent(c2, p2);
        mgr.set_parent(g2, c2);

        mgr.set_scene_paused(scene_id::test_scene1, true);
        for (entity e : { p1, c1, g1, p2, c2, g2 })
            EXPECT_FALSE(mgr.is_active(e));

        mgr.set_scene_paused(scene_id::test_scene1, false);
        for (entity e : { p1, c1, g1, p2, c2, g2 })
            EXPECT_TRUE(mgr.is_active(e));

        EXPECT_TRUE(in_active_extract<position>(mgr, g1));
        EXPECT_TRUE(in_active_extract<position>(mgr, g2));
    }

    // Test 5: detaching a child from a paused scene keeps it paused
    {
        mgr.clear();
        entity p = mgr.create({}, scene_id::test_scene1);
        entity c = mgr.create();
        entity c2 = mgr.create();
        mgr.set_parent(c, p);
        mgr.set_scene_paused(scene_id::test_scene1, true);

        mgr.remove_parent(c);
        EXPECT_FALSE(mgr.is_active(c));

        mgr.set_parent(c2, p);
        mgr.remove_children(p);
        EXPECT_FALSE(mgr.is_active(c2));

        mgr.set_scene_paused(scene_id::test_scene1, false);
        EXPECT_TRUE(mgr.is_active(c));
        EXPECT_TRUE(mgr.is_active(c2));
    }

    // Test 6: setting the same state again is a no-op, and only the scene's own entities are touched
    {
        mgr.clear();
        entity a = mgr.create({}, scene_id::test_scene1);
        entity b = mgr.create({}, scene_id::test_scene2);
        entity g = mgr.create();

        EXPECT_EQ(mgr.set_scene_paused(scene_id::test_scene1, true), 1u);
        EXPECT_EQ(mgr.set_scene_paused(scene_id::test_scene1, true), 0u);
        EXPECT_FALSE(mgr.is_active(a));
        EXPECT_TRUE(mgr.is_active(b));
        EXPECT_TRUE(mgr.is_active(g));

        EXPECT_EQ(mgr.set_scene_paused(scene_id::test_scene1, false), 1u);
        EXPECT_EQ(mgr.set_scene_paused(scene_id::test_scene1, false), 0u);
        EXPECT_TRUE(mgr.is_active(a));
        EXPECT_TRUE(mgr.is_active(b));
        EXPECT_TRUE(mgr.is_active(g));

        EXPECT_EQ(mgr.set_scene_paused(scene_id::test_scene2, false), 0u);

        entities fresh;
        EXPECT_EQ(fresh.set_scene_paused(scene_id::test_scene1, true), 0u);
        entity p = fresh.create();
        entity c = fresh.create();
        fresh.set_parent(c, p);
        EXPECT_TRUE(fresh.is_active(p));
        EXPECT_TRUE(fresh.is_active(c));
    }

    // Test 7: clear() forgets which scenes were paused
    {
        mgr.clear();
        mgr.create({}, scene_id::test_scene1);
        EXPECT_EQ(mgr.set_scene_paused(scene_id::test_scene1, true), 1u);

        mgr.clear();

        entity e2 = mgr.create({}, scene_id::test_scene1);
        EXPECT_EQ(mgr.set_scene_paused(scene_id::test_scene1, true), 1u);
        EXPECT_FALSE(mgr.is_active(e2));
    }

    // Test 8: resuming keeps a self-inactive middle node and its subtree inactive until it is activated
    {
        mgr.clear();
        auto [root, mid, leaf] = make_chain(mgr, scene_id::test_scene1);
        mgr.add_component<position>(leaf, position{ 1.0f, 2.0f, 3.0f });
        mgr.deactivate(mid);

        EXPECT_EQ(mgr.set_scene_paused(scene_id::test_scene1, true), 3u);
        EXPECT_EQ(mgr.set_scene_paused(scene_id::test_scene1, false), 3u);

        EXPECT_TRUE(mgr.is_active(root));
        EXPECT_FALSE(mgr.is_active(mid));
        EXPECT_FALSE(mgr.is_active(leaf));
        EXPECT_FALSE(in_active_extract<position>(mgr, leaf));

        mgr.activate(mid);

        EXPECT_TRUE(mgr.is_active(mid));
        EXPECT_TRUE(mgr.is_active(leaf));
        EXPECT_TRUE(in_active_extract<position>(mgr, leaf));
    }

    // Test 9: destroying a parent while its scene is paused leaves no stale state behind
    {
        mgr.clear();
        entity parent = mgr.create({}, scene_id::test_scene1);
        entity child = mgr.create({}, scene_id::test_scene1);
        entity other = mgr.create({}, scene_id::test_scene1);
        mgr.set_parent(child, parent);

        ASSERT_EQ(mgr.set_scene_paused(scene_id::test_scene1, true), 3u);
        mgr.destroy(parent);
        EXPECT_FALSE(mgr.valid(child));

        entity during = mgr.create({}, scene_id::test_scene1);
        ASSERT_NE(mgr.scene(during), nullptr);
        EXPECT_EQ(mgr.scene(during)->id, scene_id::test_scene1);
        EXPECT_FALSE(mgr.is_active(during));

        EXPECT_EQ(mgr.set_scene_paused(scene_id::test_scene1, false), 2u);
        EXPECT_TRUE(mgr.is_active(other));
        EXPECT_TRUE(mgr.is_active(during));

        entity after = mgr.create({}, scene_id::test_scene1);
        ASSERT_NE(mgr.scene(after), nullptr);
        EXPECT_EQ(mgr.scene(after)->id, scene_id::test_scene1);
        EXPECT_TRUE(mgr.is_active(after));
        EXPECT_EQ(mgr.scene_entities(scene_id::test_scene1).size(), 3u);
    }

    // Test 10: is_paused() is about the scene only, not about an entity's own deactivate()
    {
        mgr.clear();

        entity tagged = mgr.create({}, scene_id::test_scene1);
        entity other = mgr.create({}, scene_id::test_scene2);
        entity global = mgr.create();
        mgr.deactivate(other);
        mgr.set_scene_paused(scene_id::test_scene1, true);

        EXPECT_TRUE(mgr.is_paused(tagged));
        EXPECT_FALSE(mgr.is_paused(other));
        EXPECT_FALSE(mgr.is_paused(global));

        mgr.destroy(tagged);
        EXPECT_FALSE(mgr.is_paused(tagged));

        mgr.set_scene_paused(scene_id::test_scene1, false);
        EXPECT_FALSE(mgr.is_paused(mgr.create({}, scene_id::test_scene1)));
    }
}

//==============================================================================
//                        SetParent Follows Scene Pause
//==============================================================================

TEST_F(EntitiesTests, SetParentFollowsScenePause)
{
    // Test 1: a paused subtree adopted by a parent in an unpaused scene becomes active
    {
        mgr.clear();
        auto [root, mid, leaf] = make_chain(mgr, scene_id::test_scene2);
        entity p = mgr.create({}, scene_id::test_scene1);
        mgr.add_component<position>(leaf, position{ 1.0f, 2.0f, 3.0f });

        mgr.set_scene_paused(scene_id::test_scene2, true);
        ASSERT_FALSE(mgr.is_active(root));
        ASSERT_FALSE(mgr.is_active(mid));
        ASSERT_FALSE(mgr.is_active(leaf));

        mgr.set_parent(root, p);

        EXPECT_EQ(mgr.get_component<components::scene_tag>(root)->id, scene_id::test_scene1);
        EXPECT_EQ(mgr.get_component<components::scene_tag>(mid)->id, scene_id::test_scene1);
        EXPECT_EQ(mgr.get_component<components::scene_tag>(leaf)->id, scene_id::test_scene1);
        EXPECT_TRUE(mgr.is_active(root));
        EXPECT_TRUE(mgr.is_active(mid));
        EXPECT_TRUE(mgr.is_active(leaf));

        EXPECT_TRUE(in_active_extract<position>(mgr, leaf));
        EXPECT_TRUE(in_active_extract<const components::parent>(mgr, mid));
        for (entity e : { root, mid, leaf })
            EXPECT_TRUE(in_active_extract<const components::scene_tag>(mgr, e));

        mgr.remove_parent(root);
        EXPECT_TRUE(mgr.is_active(root));
    }

    // Test 2: a paused subtree adopted by a global parent loses its tags and becomes active
    {
        mgr.clear();
        auto [root, mid, leaf] = make_chain(mgr, scene_id::test_scene2);
        entity g = mgr.create();

        mgr.set_scene_paused(scene_id::test_scene2, true);

        mgr.set_parent(root, g);

        EXPECT_FALSE(mgr.has_component<components::scene_tag>(root));
        EXPECT_FALSE(mgr.has_component<components::scene_tag>(mid));
        EXPECT_FALSE(mgr.has_component<components::scene_tag>(leaf));
        EXPECT_TRUE(mgr.is_active(root));
        EXPECT_TRUE(mgr.is_active(mid));
        EXPECT_TRUE(mgr.is_active(leaf));
    }

    // Test 3: an active subtree adopted by a parent in a paused scene goes inactive
    {
        mgr.clear();
        auto [root, mid, leaf] = make_chain(mgr, scene_id::test_scene2);
        entity p = mgr.create({}, scene_id::test_scene1);
        mgr.add_component<position>(leaf, position{ 1.0f, 2.0f, 3.0f });

        mgr.set_scene_paused(scene_id::test_scene1, true);

        mgr.set_parent(root, p);

        EXPECT_EQ(mgr.get_component<components::scene_tag>(root)->id, scene_id::test_scene1);
        EXPECT_EQ(mgr.get_component<components::scene_tag>(mid)->id, scene_id::test_scene1);
        EXPECT_EQ(mgr.get_component<components::scene_tag>(leaf)->id, scene_id::test_scene1);
        EXPECT_FALSE(mgr.is_active(root));
        EXPECT_FALSE(mgr.is_active(mid));
        EXPECT_FALSE(mgr.is_active(leaf));

        EXPECT_FALSE(in_active_extract<position>(mgr, leaf));
        for (entity e : { root, mid, leaf })
            EXPECT_FALSE(in_active_extract<const components::scene_tag>(mgr, e));

        mgr.remove_parent(root);
        EXPECT_FALSE(mgr.is_active(root));
        EXPECT_FALSE(mgr.is_active(leaf));

        mgr.set_scene_paused(scene_id::test_scene1, false);
        EXPECT_TRUE(mgr.is_active(root));
        EXPECT_TRUE(mgr.is_active(mid));
        EXPECT_TRUE(mgr.is_active(leaf));
        for (entity e : { root, mid, leaf })
            EXPECT_TRUE(in_active_extract<const components::scene_tag>(mgr, e));
    }

    // Test 4: a self-inactive descendant stays inactive through adoption
    {
        mgr.clear();
        auto [root, mid, leaf] = make_chain(mgr, scene_id::test_scene2);
        entity p = mgr.create({}, scene_id::test_scene1);

        mgr.set_scene_paused(scene_id::test_scene2, true);
        mgr.deactivate(mid);

        mgr.set_parent(root, p);

        EXPECT_TRUE(mgr.is_active(root));
        EXPECT_FALSE(mgr.is_active(mid));
        EXPECT_FALSE(mgr.is_active(leaf));
        EXPECT_TRUE(in_active_extract<const components::scene_tag>(mgr, root));
        EXPECT_FALSE(in_active_extract<const components::scene_tag>(mgr, mid));
        EXPECT_FALSE(in_active_extract<const components::scene_tag>(mgr, leaf));

        mgr.activate(mid);
        EXPECT_TRUE(mgr.is_active(mid));
        EXPECT_TRUE(mgr.is_active(leaf));
        EXPECT_TRUE(in_active_extract<const components::scene_tag>(mgr, mid));
        EXPECT_TRUE(in_active_extract<const components::scene_tag>(mgr, leaf));
    }

    // Test 5: a paused subtree adopted into another paused scene stays inactive
    {
        mgr.clear();
        auto [root, mid, leaf] = make_chain(mgr, scene_id::test_scene2);
        entity p = mgr.create({}, scene_id::test_scene1);

        mgr.set_scene_paused(scene_id::test_scene2, true);
        mgr.set_scene_paused(scene_id::test_scene1, true);

        mgr.set_parent(root, p);

        EXPECT_FALSE(mgr.is_active(root));
        EXPECT_FALSE(mgr.is_active(mid));
        EXPECT_FALSE(mgr.is_active(leaf));
        for (entity e : { root, mid, leaf })
            EXPECT_FALSE(in_active_extract<const components::scene_tag>(mgr, e));

        mgr.remove_parent(root);
        EXPECT_FALSE(mgr.is_active(root));
    }
}

//==============================================================================
//                        Scene Freeze
//==============================================================================

TEST_F(EntitiesTests, SceneFreeze)
{
    constexpr scene_id s1 = scene_id::test_scene1;
    constexpr scene_id s2 = scene_id::test_scene2;

    // Test 1: set_scene_frozen() reports whether the state changed, is_scene_frozen() reads it back
    {
        mgr.clear();

        EXPECT_FALSE(mgr.is_scene_frozen(s1));
        EXPECT_FALSE(mgr.is_scene_frozen(s2));

        EXPECT_TRUE(mgr.set_scene_frozen(s1, true));
        EXPECT_FALSE(mgr.set_scene_frozen(s1, true));
        EXPECT_TRUE(mgr.is_scene_frozen(s1));
        EXPECT_FALSE(mgr.is_scene_frozen(s2));

        EXPECT_TRUE(mgr.set_scene_frozen(s1, false));
        EXPECT_FALSE(mgr.set_scene_frozen(s1, false));
        EXPECT_FALSE(mgr.is_scene_frozen(s1));

        // No scene_tag pool and no entities in the scene
        EXPECT_TRUE(mgr.set_scene_frozen(s1, true));
        entity e = mgr.create();
        mgr.add_component<position>(e, position{ 1.0f, 2.0f, 3.0f });
        EXPECT_TRUE(in_active_extract<position>(mgr, e));
    }

    // Test 2: is_frozen() is true only for an entity tagged with a frozen scene
    {
        mgr.clear();

        entity plain = mgr.create();
        mgr.set_scene_frozen(s1, true);
        EXPECT_FALSE(mgr.is_frozen(plain));

        entity frozen = mgr.create({}, s1);
        entity other = mgr.create({}, s2);
        entity global = mgr.create();
        entity stale = mgr.create({}, s1);
        mgr.destroy(stale);

        EXPECT_TRUE(mgr.is_frozen(frozen));
        EXPECT_FALSE(mgr.is_frozen(other));
        EXPECT_FALSE(mgr.is_frozen(global));
        EXPECT_FALSE(mgr.is_frozen(plain));
        EXPECT_FALSE(mgr.is_frozen(stale));

        mgr.deactivate(frozen);
        EXPECT_TRUE(mgr.is_frozen(frozen));

        mgr.set_scene_paused(s1, true);
        EXPECT_TRUE(mgr.is_frozen(frozen));

        mgr.set_scene_frozen(s1, false);
        EXPECT_FALSE(mgr.is_frozen(frozen));
    }

    // Test 3: freezing leaves the entity in the active partition
    {
        mgr.clear();

        entity e = mgr.create({}, s1);
        mgr.add_component<position>(e, position{ 1.0f, 2.0f, 3.0f });
        std::size_t size_before = mgr.size();

        mgr.set_scene_frozen(s1, true);

        EXPECT_TRUE(mgr.is_active(e));
        EXPECT_EQ(mgr.size(), size_before);
        EXPECT_TRUE(in_extract_with_frozen<position>(mgr, e));

        bool found = false;
        mgr.for_each_all<position>([&](entity ent, const position &pos)
        {
            if (ent != e) return;
            found = true;
            EXPECT_FLOAT_EQ(pos.x, 1.0f);
            EXPECT_FLOAT_EQ(pos.y, 2.0f);
            EXPECT_FLOAT_EQ(pos.z, 3.0f);
        });
        EXPECT_TRUE(found);
    }

    // Test 4: extract() skips frozen entities, extract_with_frozen() returns them
    {
        mgr.clear();

        entity a = mgr.create({}, s1);
        entity b = mgr.create({}, s2);
        entity g = mgr.create();
        for (entity e : { a, b, g })
        {
            mgr.add_component<position>(e, position{ 1.0f, 0.0f, 0.0f });
            mgr.add_component<velocity>(e, velocity{ 0.0f, 1.0f, 0.0f });
        }

        mgr.set_scene_frozen(s1, true);

        EXPECT_EQ(sorted(entities_of(mgr.extract<position>())), sorted({ b, g }));
        EXPECT_EQ((sorted(entities_of(mgr.extract<position, velocity>()))), sorted({ b, g }));
        EXPECT_EQ((sorted(entities_of(mgr.extract_with_frozen<position, velocity>()))), sorted({ a, b, g }));
        EXPECT_EQ(sorted(entities_of(mgr.extract<const components::scene_tag>())), sorted({ b }));

        const entities &const_mgr = mgr;
        EXPECT_EQ(sorted(entities_of(const_mgr.extract<position>())), sorted({ b, g }));
        EXPECT_EQ(sorted(entities_of(const_mgr.extract_with_frozen<position>())), sorted({ a, b, g }));
    }

    // Test 5: for_each() skips frozen entities, for_each_all() does not
    {
        mgr.clear();

        entity a = mgr.create({}, s1);
        entity b = mgr.create({}, s2);
        entity g = mgr.create();
        for (entity e : { a, b, g })
            mgr.add_component<position>(e, position{ 1.0f, 0.0f, 0.0f });

        mgr.set_scene_frozen(s1, true);

        std::vector<entity> visited;
        mgr.for_each<position>([&](entity e, position &pos)
        {
            visited.push_back(e);
            pos.x += 10.0f;
        });
        EXPECT_EQ(sorted(visited), sorted({ b, g }));
        EXPECT_FLOAT_EQ(mgr.get_component<position>(a)->x, 1.0f);
        EXPECT_FLOAT_EQ(mgr.get_component<position>(b)->x, 11.0f);
        EXPECT_FLOAT_EQ(mgr.get_component<position>(g)->x, 11.0f);

        visited.clear();
        const entities &const_mgr = mgr;
        const_mgr.for_each<position>([&](entity e, const position &) { visited.push_back(e); });
        EXPECT_EQ(sorted(visited), sorted({ b, g }));

        visited.clear();
        mgr.for_each_all<position>([&](entity e, const position &) { visited.push_back(e); });
        EXPECT_EQ(sorted(visited), sorted({ a, b, g }));
    }

    // Test 6: unfreezing brings the entities back, only the unfrozen scene
    {
        mgr.clear();

        entity a = mgr.create({}, s1);
        entity b = mgr.create({}, s2);
        mgr.add_component<position>(a, position{ 1.0f, 2.0f, 3.0f });
        mgr.add_component<position>(b, position{ 4.0f, 5.0f, 6.0f });

        mgr.set_scene_frozen(s1, true);
        mgr.set_scene_frozen(s2, true);
        EXPECT_TRUE(entities_of(mgr.extract<position>()).empty());

        mgr.set_scene_frozen(s1, false);

        EXPECT_TRUE(mgr.is_active(a));
        EXPECT_TRUE(in_active_extract<position>(mgr, a));
        EXPECT_FALSE(in_active_extract<position>(mgr, b));
        EXPECT_FLOAT_EQ(mgr.get_component<position>(a)->x, 1.0f);

        std::vector<entity> visited;
        mgr.for_each<position>([&](entity e, const position &) { visited.push_back(e); });
        EXPECT_EQ(visited, std::vector<entity>{ a });
    }

    // Test 7: freezing is independent of the entity's own active state
    {
        mgr.clear();

        entity a = mgr.create({}, s1);
        mgr.add_component<position>(a, position{ 1.0f, 0.0f, 0.0f });

        mgr.set_scene_frozen(s1, true);
        mgr.deactivate(a);
        mgr.set_scene_frozen(s1, false);

        EXPECT_FALSE(mgr.is_active(a));
        EXPECT_FALSE(in_active_extract<position>(mgr, a));

        mgr.set_scene_frozen(s1, true);
        mgr.activate(a);

        EXPECT_TRUE(mgr.is_active(a));
        EXPECT_FALSE(in_active_extract<position>(mgr, a));
        EXPECT_TRUE(in_extract_with_frozen<position>(mgr, a));
    }

    // Test 8: entities created into a frozen scene are frozen at once
    {
        mgr.clear();
        mgr.set_scene_frozen(s1, true);

        entity a = mgr.create({}, s1);
        mgr.add_component<position>(a, position{ 1.0f, 0.0f, 0.0f });
        entity b = mgr.create({}, s2);
        mgr.add_component<position>(b, position{ 2.0f, 0.0f, 0.0f });

        EXPECT_TRUE(mgr.is_active(a));
        EXPECT_TRUE(in_extract_with_frozen<position>(mgr, a));
        EXPECT_FALSE(in_active_extract<position>(mgr, a));
        EXPECT_TRUE(in_active_extract<position>(mgr, b));

        // A recycled id carries no scene_tag, so it isn't frozen
        mgr.destroy(a);
        entity g = mgr.create();
        mgr.add_component<position>(g, position{ 3.0f, 0.0f, 0.0f });
        EXPECT_EQ(g.id(), a.id());
        EXPECT_TRUE(in_active_extract<position>(mgr, g));
        EXPECT_FALSE(mgr.is_frozen(g));
    }

    // Test 9: clear() forgets the frozen scenes
    {
        mgr.clear();
        mgr.set_scene_frozen(s1, true);
        mgr.clear();

        EXPECT_FALSE(mgr.is_scene_frozen(s1));

        entity e = mgr.create({}, s1);
        mgr.add_component<position>(e, position{ 1.0f, 0.0f, 0.0f });
        EXPECT_TRUE(in_active_extract<position>(mgr, e));
        EXPECT_TRUE(mgr.set_scene_frozen(s1, true));
    }
}

TEST_F(EntitiesTests, SceneFreezeWithHierarchyAndPause)
{
    constexpr scene_id s1 = scene_id::test_scene1;
    constexpr scene_id s2 = scene_id::test_scene2;

    // Test 1: reparenting into a frozen scene freezes the whole subtree
    {
        mgr.clear();

        auto [root, mid, leaf] = make_chain(mgr, s2);
        entity p = mgr.create({}, s1);
        mgr.add_component<position>(p, position{ 0.0f, 0.0f, 0.0f });
        mgr.add_component<position>(leaf, position{ 1.0f, 0.0f, 0.0f });
        mgr.set_scene_frozen(s1, true);
        EXPECT_TRUE(in_active_extract<position>(mgr, leaf));

        mgr.set_parent(root, p);

        for (entity e : { root, mid, leaf })
        {
            EXPECT_EQ(mgr.scene(e)->id, s1);
            EXPECT_TRUE(mgr.is_active(e));
        }
        EXPECT_FALSE(in_active_extract<position>(mgr, leaf));
        EXPECT_TRUE(in_extract_with_frozen<position>(mgr, leaf));
    }

    // Test 2: reparenting out of a frozen scene makes the subtree visible
    {
        mgr.clear();
        mgr.set_scene_frozen(s1, true);

        auto [root, mid, leaf] = make_chain(mgr, s1);
        mgr.add_component<position>(leaf, position{ 1.0f, 0.0f, 0.0f });
        EXPECT_FALSE(in_active_extract<position>(mgr, leaf));

        entity other = mgr.create({}, s2);
        mgr.set_parent(root, other);

        EXPECT_TRUE(mgr.is_active(leaf));
        EXPECT_TRUE(in_active_extract<position>(mgr, leaf));

        // Adopted by a global parent, the subtree loses its tags and is never frozen
        mgr.set_scene_frozen(s1, false);
        auto [root2, mid2, leaf2] = make_chain(mgr, s1);
        mgr.add_component<position>(leaf2, position{ 2.0f, 0.0f, 0.0f });
        entity global = mgr.create();
        mgr.set_parent(root2, global);
        mgr.set_scene_frozen(s1, true);

        EXPECT_EQ(mgr.scene(leaf2), nullptr);
        EXPECT_TRUE(in_active_extract<position>(mgr, leaf2));
    }

    // Test 3: detaching a child keeps its scene, so it stays frozen
    {
        mgr.clear();

        entity p1 = mgr.create({}, s1);
        entity c1 = mgr.create();
        entity p2 = mgr.create({}, s1);
        entity c2 = mgr.create();
        mgr.add_component<position>(c1, position{ 1.0f, 0.0f, 0.0f });
        mgr.add_component<position>(c2, position{ 2.0f, 0.0f, 0.0f });
        mgr.set_parent(c1, p1);
        mgr.set_parent(c2, p2);
        mgr.set_scene_frozen(s1, true);

        mgr.remove_parent(c1);
        EXPECT_EQ(mgr.scene(c1)->id, s1);
        EXPECT_FALSE(in_active_extract<position>(mgr, c1));

        mgr.remove_children(p2);
        EXPECT_EQ(mgr.scene(c2)->id, s1);
        EXPECT_FALSE(in_active_extract<position>(mgr, c2));
    }

    // Test 4: a paused scene is outside both extractions, the freeze applies again on resume
    {
        mgr.clear();

        entity e = mgr.create({}, s1);
        mgr.add_component<position>(e, position{ 1.0f, 0.0f, 0.0f });

        mgr.set_scene_frozen(s1, true);
        mgr.set_scene_paused(s1, true);

        EXPECT_FALSE(mgr.is_active(e));
        EXPECT_FALSE(in_active_extract<position>(mgr, e));
        EXPECT_FALSE(in_extract_with_frozen<position>(mgr, e));
        EXPECT_TRUE(mgr.is_scene_frozen(s1));

        EXPECT_EQ(mgr.set_scene_paused(s1, false), 1u);

        EXPECT_TRUE(mgr.is_active(e));
        EXPECT_FALSE(in_active_extract<position>(mgr, e));
        EXPECT_TRUE(in_extract_with_frozen<position>(mgr, e));

        // Freezing while the scene is paused ends the same way
        mgr.set_scene_frozen(s1, false);
        mgr.set_scene_paused(s1, true);
        mgr.set_scene_frozen(s1, true);
        mgr.set_scene_paused(s1, false);

        EXPECT_TRUE(mgr.is_active(e));
        EXPECT_FALSE(in_active_extract<position>(mgr, e));
        EXPECT_TRUE(in_extract_with_frozen<position>(mgr, e));

        // Unfreezing while paused leaves it visible on resume
        mgr.set_scene_paused(s1, true);
        mgr.set_scene_frozen(s1, false);
        EXPECT_EQ(mgr.set_scene_paused(s1, false), 1u);

        EXPECT_TRUE(in_active_extract<position>(mgr, e));
    }

    // Test 5: destroying a frozen parent cascades as usual and keeps the scene frozen
    {
        mgr.clear();

        auto [root, mid, leaf] = make_chain(mgr, s1);
        entity other = mgr.create({}, s1);
        for (entity e : { root, mid, leaf, other })
            mgr.add_component<position>(e, position{ 1.0f, 0.0f, 0.0f });
        mgr.set_scene_frozen(s1, true);

        mgr.destroy(root);

        for (entity e : { root, mid, leaf })
            EXPECT_FALSE(mgr.valid(e));
        EXPECT_TRUE(mgr.is_scene_frozen(s1));
        EXPECT_FALSE(in_active_extract<position>(mgr, other));
        EXPECT_EQ(sorted(entities_of(mgr.extract_with_frozen<position>())), sorted({ other }));
    }
}

TEST_F(EntitiesTests, SceneFreezeMidIteration)
{
    constexpr scene_id s1 = scene_id::test_scene1;
    constexpr scene_id s2 = scene_id::test_scene2;
    constexpr scene_id s3 = scene_id::test_scene3;

    // Test 1: a freeze made inside the callback applies to the rest of the loop
    {
        mgr.clear();

        for (int i = 0; i < 4; ++i)
        {
            entity e = mgr.create({}, s1);
            mgr.add_component<position>(e, position{ 0.0f, 0.0f, 0.0f });
        }

        int visited = 0;
        mgr.for_each<position>([&](entity, position &)
        {
            ++visited;
            mgr.set_scene_frozen(s1, true);
        });
        EXPECT_EQ(visited, 1);
    }

    // Test 2: so does an unfreeze, the trigger has to be an entity that is still visible
    {
        mgr.clear();
        mgr.set_scene_frozen(s1, true);

        entity trigger = mgr.create();
        mgr.add_component<position>(trigger, position{ 0.0f, 0.0f, 0.0f });
        for (int i = 0; i < 3; ++i)
        {
            entity e = mgr.create({}, s1);
            mgr.add_component<position>(e, position{ 0.0f, 0.0f, 0.0f });
        }

        int visited = 0;
        mgr.for_each<position>([&](entity e, position &)
        {
            ++visited;
            if (e == trigger) mgr.set_scene_frozen(s1, false);
        });
        EXPECT_EQ(visited, 4);
    }

    // Test 3: the frozen list grows several times during one loop
    {
        mgr.clear();

        const std::array<scene_id, 3> scenes = { s1, s2, s3 };
        for (int i = 0; i < 3; ++i)
        {
            entity e = mgr.create();
            mgr.add_component<position>(e, position{ 0.0f, 0.0f, 0.0f });
        }
        for (scene_id s : scenes)
            for (int i = 0; i < 2; ++i)
            {
                entity e = mgr.create({}, s);
                mgr.add_component<position>(e, position{ 0.0f, 0.0f, 0.0f });
            }

        std::size_t visited = 0;
        mgr.for_each<position>([&](entity, position &)
        {
            mgr.set_scene_frozen(scenes[visited], true);
            ++visited;
        });
        EXPECT_EQ(visited, 3u);
        for (scene_id s : scenes)
            EXPECT_TRUE(mgr.is_scene_frozen(s));
    }
}

TEST_F(EntitiesTests, SceneFreezeSurvivesMove)
{
    constexpr scene_id s1 = scene_id::test_scene1;

    entities source;
    entity e = source.create({}, s1);
    source.add_component<position>(e, position{ 1.0f, 0.0f, 0.0f });
    source.set_scene_frozen(s1, true);

    entities dest(std::move(source));

    EXPECT_TRUE(dest.is_scene_frozen(s1));
    EXPECT_FALSE(dest.set_scene_frozen(s1, true));
    EXPECT_TRUE(dest.is_active(e));
    EXPECT_FALSE(in_active_extract<position>(dest, e));
    EXPECT_TRUE(in_extract_with_frozen<position>(dest, e));

    EXPECT_FALSE(source.is_scene_frozen(s1));
    entity fresh = source.create({}, s1);
    source.add_component<position>(fresh, position{ 2.0f, 0.0f, 0.0f });
    EXPECT_TRUE(in_active_extract<position>(source, fresh));
}

//==============================================================================
//                        Add Component To Inactive Entity
//==============================================================================

TEST_F(EntitiesTests, AddComponentToInactiveEntity)
{
    // Test 1: add_component() on an already-deactivated entity inserts the new component
    // straight into the inactive partition - it's hidden from extract<>() until activate(),
    // even though it was never itself explicitly deactivated. The pointer returned by
    // add_component() must stay valid immediately after the call (regression guard against the
    // internal deactivate-on-insert swap relocating it before the caller reads from it).
    {
        mgr.clear();
        entity e = mgr.create();
        mgr.add_component<position>(e, position{ 1.0f, 2.0f, 3.0f });
        mgr.deactivate(e);

        velocity *vel_ref = mgr.add_component<velocity>(e, velocity{ 4.0f, 5.0f, 6.0f });

        // Pointer is valid right away, not just via a fresh get_component() afterward
        ASSERT_NE(vel_ref, nullptr);
        EXPECT_EQ(vel_ref->dx, 4.0f);
        EXPECT_EQ(vel_ref->dy, 5.0f);
        EXPECT_EQ(vel_ref->dz, 6.0f);

        bool found_single = false;
        for (auto [ent, vel] : mgr.extract<velocity>())
            if (ent == e) found_single = true;
        EXPECT_FALSE(found_single);

        bool found_multi = false;
        for (auto [ent, pos, vel] : mgr.extract<position, velocity>())
            if (ent == e) found_multi = true;
        EXPECT_FALSE(found_multi);

        // Direct lookup still works regardless of active state
        velocity *vel = mgr.get_component<velocity>(e);
        ASSERT_NE(vel, nullptr);
        EXPECT_EQ(vel->dx, 4.0f);
        EXPECT_EQ(vel->dy, 5.0f);
        EXPECT_EQ(vel->dz, 6.0f);

        mgr.activate(e);

        bool found_single_active = false;
        for (auto [ent, v] : mgr.extract<velocity>())
            if (ent == e) found_single_active = true;
        EXPECT_TRUE(found_single_active);

        bool found_multi_active = false;
        for (auto [ent, pos, v] : mgr.extract<position, velocity>())
        {
            if (ent == e)
            {
                found_multi_active = true;
                EXPECT_EQ(pos.x, 1.0f);
                EXPECT_EQ(pos.y, 2.0f);
                EXPECT_EQ(pos.z, 3.0f);
                EXPECT_EQ(v.dx, 4.0f);
                EXPECT_EQ(v.dy, 5.0f);
                EXPECT_EQ(v.dz, 6.0f);
            }
        }
        EXPECT_TRUE(found_multi_active);
    }

    // Test 2: set_parent() on an already-deactivated child propagates that same inactive state
    // into its freshly-inserted parent component, instead of defaulting it to active
    {
        mgr.clear();
        entity child = mgr.create();
        mgr.deactivate(child);

        entity parent = mgr.create();
        mgr.set_parent(child, parent);

        bool found = false;
        for (auto [ent, p] : mgr.extract<const components::parent>())
            if (ent == child) found = true;
        EXPECT_FALSE(found);

        // Direct lookup unaffected by active state
        EXPECT_TRUE(mgr.has_component<components::parent>(child));
        ASSERT_NE(mgr.get_component<components::parent>(child), nullptr);
        EXPECT_EQ(mgr.get_component<components::parent>(child)->handle, parent);
    }
}

//==============================================================================
//                        Read-Only Components
//==============================================================================

TEST_F(EntitiesTests, WorldTransformIsReadOnly)
{
    using components::world_transform;

    static_assert(
        std::is_same_v<decltype(mgr.get_component<world_transform>(entity::invalid())), const world_transform *>);
    static_assert(
        std::is_same_v<decltype(mgr.get_component<components::transform>(entity::invalid())), components::transform *>);
    static_assert(allowed_access<const world_transform>);
    static_assert(allowed_access<const world_transform &>);
    static_assert(!allowed_access<world_transform>);
    static_assert(!allowed_access<world_transform &>);
    static_assert(allowed_access<components::transform>);

    components::transform t;
    t.position.x = 2.0f;
    entity e = mgr.create(t);

    // Test 1: for_each() and for_each_all() pass it as const
    {
        int visited = 0;
        const auto check = [&visited, e](entity found, auto &world)
        {
            static_assert(std::is_same_v<decltype(world), const world_transform &>);
            EXPECT_EQ(found, e);
            EXPECT_NEAR(world.position().x, 2.0f, 1e-5f);
            ++visited;
        };
        mgr.for_each<world_transform>(check);
        mgr.for_each_all<world_transform>(check);
        EXPECT_EQ(visited, 2);
    }

    // Test 2: extract() and extract_with_frozen() take it as const
    {
        EXPECT_EQ(test_utils::entities_of(mgr.extract<const world_transform>()), (std::vector<entity>{ e }));
        EXPECT_EQ(test_utils::entities_of(mgr.extract_with_frozen<const world_transform>()),
                  (std::vector<entity>{ e }));
    }
}

TEST_F(EntitiesTests, EngineManagedComponentsAreReadOnly)
{
    using components::children;
    using components::parent;
    using components::scene_tag;

    static_assert(std::is_same_v<decltype(mgr.get_component<parent>(entity::invalid())), const parent *>);
    static_assert(std::is_same_v<decltype(mgr.get_component<children>(entity::invalid())), const children *>);
    static_assert(std::is_same_v<decltype(mgr.get_component<scene_tag>(entity::invalid())), const scene_tag *>);
    static_assert(!allowed_access<parent> && !allowed_access<parent &> && allowed_access<const parent>);
    static_assert(!allowed_access<children> && !allowed_access<children &> && allowed_access<const children>);
    static_assert(!allowed_access<scene_tag> && !allowed_access<scene_tag &> && allowed_access<const scene_tag>);

    entity root = mgr.create(components::transform{}, scene_id{ 1 });
    entity child = mgr.create();
    mgr.set_parent(child, root);

    // Test 1: for_each() and for_each_all() pass them as const
    {
        int visited = 0;
        const auto check = [&visited](entity, auto &component)
        {
            static_assert(std::is_const_v<std::remove_reference_t<decltype(component)>>);
            ++visited;
        };
        mgr.for_each<parent>(check);
        mgr.for_each<children>(check);
        mgr.for_each<scene_tag>(check);
        mgr.for_each_all<parent>(check);
        mgr.for_each_all<children>(check);
        mgr.for_each_all<scene_tag>(check);
        EXPECT_EQ(visited, 8); // one parent, one children and two scene_tags, seen twice
    }

    // Test 2: extract() and extract_with_frozen() take them as const
    {
        EXPECT_EQ(test_utils::entities_of(mgr.extract<const parent, const scene_tag>()),
                  (std::vector<entity>{ child }));
        EXPECT_EQ(test_utils::entities_of(mgr.extract_with_frozen<const children>()), (std::vector<entity>{ root }));
    }
}

//==============================================================================
//                        Deep Hierarchy Cascade (iterative worklist, not recursion)
//==============================================================================

TEST_F(EntitiesTests, DeepHierarchyCascade)
{
    // destroy(), set_active() and set_parent()'s retag walk cascade a hierarchy via an explicit std::vector-backed
    // worklist, deliberately not recursion, so a malformed/deep parent chain can't stack-overflow. Every other test in
    // this file tops out at 2-3 levels deep, so a recursive rewrite of either cascade would pass the whole suite - this
    // is the one guard deep enough to actually catch that regression. Chain is built leaf-first (each new entity
    // becomes the parent of the previous one) so set_parent()'s own cycle-detection ancestor walk stays O(1) per call -
    // the walk starts at the brand-new parent, which has no ancestors yet.
    constexpr std::size_t DEPTH = 50000;

    std::vector<entity> chain;
    chain.reserve(DEPTH + 1);

    entity leaf = mgr.create();
    chain.push_back(leaf);
    entity current = leaf;
    for (std::size_t i = 0; i < DEPTH; ++i)
    {
        entity next = mgr.create();
        mgr.set_parent(current, next);
        chain.push_back(next);
        current = next;
    }

    entity deepest = chain.front();
    entity root = chain.back();

    // Test 1: deactivate(root) cascades world_active = false all the way down to the deepest
    // descendant, tens of thousands of levels away
    {
        mgr.deactivate(root);
        EXPECT_FALSE(mgr.is_active(deepest));
    }

    // Test 2: activate(root) cascades world_active = true back down to the deepest descendant
    {
        mgr.activate(root);
        EXPECT_TRUE(mgr.is_active(deepest));
    }

    // Test 3: a self-deactivated midpoint still suppresses everything below it (down to deepest)
    // through a root-level deactivate()/activate() cycle, while everything between root and the
    // midpoint - never touched itself - comes back active. Same self/world-split invariant as
    // SelfActiveCascade, just exercised at depth instead of on a 2-3 node tree.
    {
        entity midpoint = chain[chain.size() / 2];
        entity near_root = chain[chain.size() - 2]; // ancestor of midpoint, child of root

        mgr.deactivate(midpoint); // self_active(midpoint) = false, doesn't touch anyone else

        mgr.deactivate(root);
        mgr.activate(root);

        EXPECT_FALSE(mgr.is_active(midpoint)); // own self_active still false
        EXPECT_FALSE(mgr.is_active(deepest));  // descendant of a world-inactive midpoint
        EXPECT_TRUE(mgr.is_active(near_root)); // ancestor of midpoint, restored with root
    }

    // Test 4: set_parent() retags the whole chain into a paused parent's scene and inactivates it,
    // and a global parent clears the tags again
    {
        entity p = mgr.create({}, scene_id::test_scene1);
        mgr.set_scene_paused(scene_id::test_scene1, true);
        entity near_root = chain[chain.size() - 2];

        mgr.set_parent(root, p);

        ASSERT_NE(mgr.get_component<components::scene_tag>(deepest), nullptr);
        EXPECT_EQ(mgr.get_component<components::scene_tag>(deepest)->id, scene_id::test_scene1);
        EXPECT_FALSE(mgr.is_active(deepest));
        EXPECT_FALSE(mgr.is_active(near_root));

        mgr.remove_parent(root);
        EXPECT_FALSE(mgr.is_active(near_root));

        entity g = mgr.create();
        mgr.set_parent(root, g);

        EXPECT_TRUE(mgr.is_active(near_root));
        EXPECT_FALSE(mgr.is_active(deepest));
        EXPECT_FALSE(mgr.has_component<components::scene_tag>(deepest));

        mgr.remove_parent(root);
        mgr.destroy(g);
        mgr.destroy(p);
    }

    // Test 5: destroy(root) cascades removal all the way down to the deepest descendant
    {
        mgr.destroy(root);

        EXPECT_FALSE(mgr.valid(root));
        EXPECT_FALSE(mgr.valid(deepest));
        EXPECT_EQ(mgr.size(), 0u);
    }
}

//==============================================================================
//                        Mandatory World Transform
//==============================================================================

TEST_F(EntitiesTests, MandatoryWorldTransform)
{
    components::transform initial;
    initial.position = glm::vec3(1.0f, 2.0f, 3.0f);
    initial.rotation = glm::angleAxis(glm::radians(90.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    initial.scale = glm::vec3(2.0f, 3.0f, 4.0f);

    // Test 1: create() adds it with the matrix of the initial transform
    {
        entity e = mgr.create(initial);

        const auto *world = mgr.get_component<components::world_transform>(e);
        ASSERT_NE(world, nullptr);
        expect_mat4_near(world->model_matrix, initial.local_matrix());
    }

    // Test 2: an entity created into a paused scene gets it too, and starts inactive
    {
        mgr.set_scene_paused(scene_id::test_scene1, true);
        entity e = mgr.create(initial, scene_id::test_scene1);

        EXPECT_FALSE(mgr.is_active(e));
        const auto *world = mgr.get_component<components::world_transform>(e);
        ASSERT_NE(world, nullptr);
        expect_mat4_near(world->model_matrix, initial.local_matrix());
    }
}

//==============================================================================
//                        Transform Pools Order
//==============================================================================

TEST_F(EntitiesTests, TransformPoolsKeepTheSameOrder)
{
    std::vector<entity> spawned;
    for (int i = 0; i < 6; ++i)
        spawned.push_back(mgr.create({}, scene_id::test_scene1));
    entity global = mgr.create();

    // Test 1: after spawn
    {
        expect_same_pool_order(mgr);
    }

    // Test 2: after destroy and id reuse
    {
        mgr.destroy(spawned[1]);
        expect_same_pool_order(mgr);

        spawned[1] = mgr.create({}, scene_id::test_scene1);
        expect_same_pool_order(mgr);
    }

    // Test 3: after deactivate and activate
    {
        mgr.deactivate(spawned[0]);
        mgr.deactivate(spawned[3]);
        expect_same_pool_order(mgr);

        mgr.activate(spawned[0]);
        expect_same_pool_order(mgr);
    }

    // Test 4: after reparent, under an active and an inactive parent
    {
        mgr.set_parent(spawned[4], spawned[3]);
        expect_same_pool_order(mgr);

        mgr.set_parent(spawned[4], spawned[2]);
        expect_same_pool_order(mgr);

        mgr.remove_parent(spawned[4]);
        expect_same_pool_order(mgr);
    }

    // Test 5: after scene pause, create into the paused scene, and resume
    {
        mgr.set_scene_paused(scene_id::test_scene1, true);
        expect_same_pool_order(mgr);

        mgr.create({}, scene_id::test_scene1);
        mgr.destroy(global);
        expect_same_pool_order(mgr);

        mgr.set_scene_paused(scene_id::test_scene1, false);
        expect_same_pool_order(mgr);
    }
}

//==============================================================================
//                        Camera Pairing
//==============================================================================

TEST_F(EntitiesTests, CameraPairing)
{
    components::camera wide;
    wide.fov = 1.5f;
    const components::camera_matrices custom{ glm::mat4(2.0f), glm::mat4(3.0f) };

    // Test 1: adding a camera adds default matrices, and still returns the camera
    {
        entity e = mgr.create();
        components::camera *cam = mgr.add_component<components::camera>(e, wide);

        ASSERT_NE(cam, nullptr);
        EXPECT_EQ(cam, mgr.get_component<components::camera>(e));
        EXPECT_NEAR(cam->fov, 1.5f, 1e-5f);

        const components::camera_matrices *matrices = mgr.get_component<components::camera_matrices>(e);
        ASSERT_NE(matrices, nullptr);
        expect_mat4_near(matrices->view, glm::mat4(1.0f));
        expect_mat4_near(matrices->projection, glm::mat4(1.0f));
        EXPECT_TRUE(in_active_extract<components::camera_matrices>(mgr, e));
    }

    // Test 2: on an inactive entity both start inactive, and both come back
    {
        entity e = mgr.create();
        mgr.deactivate(e);
        mgr.add_component<components::camera>(e);

        EXPECT_TRUE(mgr.has_component<components::camera_matrices>(e));
        EXPECT_FALSE(in_active_extract<components::camera>(mgr, e));
        EXPECT_FALSE(in_active_extract<components::camera_matrices>(mgr, e));

        mgr.activate(e);
        EXPECT_TRUE(in_active_extract<components::camera>(mgr, e));
        EXPECT_TRUE(in_active_extract<components::camera_matrices>(mgr, e));
    }

    // Test 3: matrices that are already there keep their values
    {
        entity e = mgr.create();
        mgr.add_component<components::camera_matrices>(e, custom);
        mgr.add_component<components::camera>(e);

        expect_mat4_near(mgr.get_component<components::camera_matrices>(e)->view, custom.view);
        expect_mat4_near(mgr.get_component<components::camera_matrices>(e)->projection, custom.projection);
    }

    // Test 4: removing the camera removes both, other entities keep theirs
    {
        entity e = mgr.create();
        entity other = mgr.create();
        mgr.add_component<components::camera>(e);
        mgr.add_component<components::camera>(other);
        mgr.remove_component<components::camera>(e);

        EXPECT_FALSE(mgr.has_component<components::camera>(e));
        EXPECT_FALSE(mgr.has_component<components::camera_matrices>(e));
        EXPECT_TRUE(mgr.has_component<components::camera>(other));
        EXPECT_TRUE(mgr.has_component<components::camera_matrices>(other));
    }

    // Test 5: matrices can be added and removed without a camera
    {
        entity e = mgr.create();
        mgr.add_component<components::camera_matrices>(e, custom);
        EXPECT_FALSE(mgr.has_component<components::camera>(e));

        mgr.remove_component<components::camera>(e);
        EXPECT_TRUE(mgr.has_component<components::camera_matrices>(e));

        mgr.remove_component<components::camera_matrices>(e);
        EXPECT_FALSE(mgr.has_component<components::camera_matrices>(e));
    }

    // Test 6: removing only the matrices keeps the camera
    {
        entity e = mgr.create();
        mgr.add_component<components::camera>(e);
        mgr.remove_component<components::camera_matrices>(e);

        EXPECT_TRUE(mgr.has_component<components::camera>(e));
        EXPECT_FALSE(mgr.has_component<components::camera_matrices>(e));
    }

    // Test 7: set_component() on an entity without a camera adds both
    {
        entity e = mgr.create();
        mgr.set_component<components::camera>(e, wide);

        ASSERT_TRUE(mgr.has_component<components::camera>(e));
        EXPECT_NEAR(mgr.get_component<components::camera>(e)->fov, 1.5f, 1e-5f);
        EXPECT_TRUE(mgr.has_component<components::camera_matrices>(e));
    }
}
