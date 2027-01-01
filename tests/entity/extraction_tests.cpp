#include <gamecoe/entity/entities.hpp>
#include <support/scene_id.hpp>
#include <support/test_utils.hpp>
#include <gtest/gtest.h>
#include <testcoe.hpp>
#include <cstddef>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

using namespace gamecoe;

//==============================================================================
//                    Test Component Types
//==============================================================================

struct transform
{
    float x, y, z;

    bool operator==(const transform &other) const { return x == other.x && y == other.y && z == other.z; }
};

struct velocity
{
    float dx, dy, dz;

    bool operator==(const velocity &other) const { return dx == other.dx && dy == other.dy && dz == other.dz; }
};

struct health
{
    int value;

    bool operator==(const health &other) const { return value == other.value; }
};

namespace
{
    using test_utils::entities_of;
    using test_utils::sorted;
} // namespace

//==============================================================================
//                    ExtractionTests - Multi-component query tests
//==============================================================================

TESTCOE_DESCRIBE_SUITE(ExtractionTests, "Extraction system tests");
class ExtractionTests : public ::testing::Test
{
protected:
    entities mgr;
};

//==============================================================================
//                        Basic Extraction and Filtering
//==============================================================================

TEST_F(ExtractionTests, BasicExtractionAndFiltering)
{
    // Setup: Create entities with different component combinations
    entity e1 = mgr.create();
    mgr.add_component<transform>(e1, transform{ 1.0f, 0.0f, 0.0f });

    entity e2 = mgr.create();
    mgr.add_component<velocity>(e2, velocity{ 0.1f, 0.0f, 0.0f });

    entity e3 = mgr.create();
    mgr.add_component<transform>(e3, transform{ 3.0f, 0.0f, 0.0f });
    mgr.add_component<velocity>(e3, velocity{ 0.3f, 0.0f, 0.0f });

    entity e4 = mgr.create();
    mgr.add_component<transform>(e4, transform{ 4.0f, 0.0f, 0.0f });
    mgr.add_component<velocity>(e4, velocity{ 0.4f, 0.0f, 0.0f });

    entity e5 = mgr.create();
    mgr.add_component<transform>(e5, transform{ 5.0f, 0.0f, 0.0f });

    // Test 1: Extract single component (transform)
    {
        std::vector<entity> found_entities;
        auto extracted = mgr.extract<transform>();

        for (auto [e, t] : extracted)
        {
            found_entities.push_back(e);
        }

        EXPECT_EQ(found_entities.size(), 4); // e1, e3, e4, e5
        EXPECT_TRUE(test_utils::has(found_entities, e1));
        EXPECT_TRUE(test_utils::has(found_entities, e3));
        EXPECT_TRUE(test_utils::has(found_entities, e4));
        EXPECT_TRUE(test_utils::has(found_entities, e5));
    }

    // Test 2: Extract single component (velocity)
    {
        std::vector<entity> found_entities;
        auto extracted = mgr.extract<velocity>();

        for (auto [e, v] : extracted)
        {
            found_entities.push_back(e);
        }

        EXPECT_EQ(found_entities.size(), 3); // e2, e3, e4
        EXPECT_TRUE(test_utils::has(found_entities, e2));
        EXPECT_TRUE(test_utils::has(found_entities, e3));
        EXPECT_TRUE(test_utils::has(found_entities, e4));
    }

    // Test 3: Extract multiple components (transform + velocity)
    {
        std::vector<entity> found_entities;
        auto extracted = mgr.extract<transform, velocity>();

        for (auto [e, t, v] : extracted)
        {
            found_entities.push_back(e);
            EXPECT_TRUE(mgr.has_component<transform>(e));
            EXPECT_TRUE(mgr.has_component<velocity>(e));
        }

        EXPECT_EQ(found_entities.size(), 2); // Only e3 and e4
        EXPECT_TRUE(test_utils::has(found_entities, e3));
        EXPECT_TRUE(test_utils::has(found_entities, e4));
    }

    // Test 4: Verify component values can be read correctly
    {
        auto extracted = mgr.extract<transform, velocity>();
        for (auto [e, t, v] : extracted)
        {
            if (e == e3)
            {
                EXPECT_EQ(t.x, 3.0f);
                EXPECT_EQ(v.dx, 0.3f);
            }
            else if (e == e4)
            {
                EXPECT_EQ(t.x, 4.0f);
                EXPECT_EQ(v.dx, 0.4f);
            }
        }
    }

    // Test 5: Verify component values can be modified
    {
        auto extracted = mgr.extract<transform>();
        for (auto [e, t] : extracted)
        {
            t.x += 100.0f;
        }

        EXPECT_EQ(mgr.get_component<transform>(e1)->x, 101.0f);
        EXPECT_EQ(mgr.get_component<transform>(e3)->x, 103.0f);
        EXPECT_EQ(mgr.get_component<transform>(e4)->x, 104.0f);
        EXPECT_EQ(mgr.get_component<transform>(e5)->x, 105.0f);
    }
}

//==============================================================================
//                        Empty and Edge Cases
//==============================================================================

TEST_F(ExtractionTests, EmptyAndEdgeCases)
{
    // Test 1: Empty entities manager
    {
        auto extracted = mgr.extract<transform>();
        EXPECT_EQ(extracted.begin(), extracted.end());

        int count = 0;
        for ([[maybe_unused]] auto [e, t] : extracted)
        {
            ++count;
        }
        EXPECT_EQ(count, 0);
    }

    // Test 2: Entities exist but none have the requested component
    {
        entity e1 = mgr.create();
        entity e2 = mgr.create();
        mgr.add_component<transform>(e1, transform{ 1.0f, 0.0f, 0.0f });
        mgr.add_component<transform>(e2, transform{ 2.0f, 0.0f, 0.0f });

        auto extracted = mgr.extract<velocity>();
        EXPECT_EQ(extracted.begin(), extracted.end());

        int count = 0;
        for ([[maybe_unused]] auto [e, v] : extracted)
        {
            ++count;
        }
        EXPECT_EQ(count, 0);
    }

    // Test 3: Request multiple components where no entity has all of them
    {
        mgr.clear();

        entity e1 = mgr.create();
        mgr.add_component<transform>(e1, transform{ 1.0f, 0.0f, 0.0f });

        entity e2 = mgr.create();
        mgr.add_component<velocity>(e2, velocity{ 0.1f, 0.0f, 0.0f });

        entity e3 = mgr.create();
        mgr.add_component<health>(e3, health{ 100 });

        // No entity has all three components
        auto extracted = mgr.extract<transform, velocity, health>();
        EXPECT_EQ(extracted.begin(), extracted.end());

        int count = 0;
        for ([[maybe_unused]] auto [e, t, v, h] : extracted)
        {
            ++count;
        }
        EXPECT_EQ(count, 0);
    }

    // Test 4: Component type that was never added to any entity
    {
        mgr.clear();
        entity e = mgr.create();
        mgr.add_component<transform>(e, transform{ 1.0f, 0.0f, 0.0f });

        auto extracted = mgr.extract<health>();
        EXPECT_EQ(extracted.begin(), extracted.end());
    }
}

//==============================================================================
//                        Active Partition Bound
//==============================================================================

TEST_F(ExtractionTests, ActivePartitionBound)
{
    // Test 1: pool selection is driven by active_size(), not size() - construct two pools
    // where the two metrics disagree on which pool is "smallest" and confirm extract<>()
    // still returns the correct (small) result set.
    //
    // transform pool: 100 total entities, only 1 stays active (99 deactivated).
    // health pool: 5 total entities, all 5 active.
    // By size(): health (5) < transform (100), so health would drive the loop.
    // By active_size(): transform (1) < health (5), so transform drives the loop.
    // The two metrics disagree. The matching entity below is the only
    // one with both components, so a correct result here means the smallest ACTIVE partition
    // was iterated correctly regardless of which pool ended up driving the loop.
    {
        entity match = mgr.create();
        mgr.add_component<transform>(match, transform{ 1.0f, 2.0f, 3.0f });
        mgr.add_component<health>(match, health{ 50 });

        for (int i = 0; i < 99; ++i)
        {
            entity e = mgr.create();
            mgr.add_component<transform>(e, transform{ static_cast<float>(i), 0.0f, 0.0f });
            mgr.deactivate(e);
        }

        for (int i = 0; i < 4; ++i)
        {
            entity e = mgr.create();
            mgr.add_component<health>(e, health{ i });
        }

        auto extracted = mgr.extract<transform, health>();

        std::vector<entity> found_entities;
        for (auto [e, t, h] : extracted)
        {
            found_entities.push_back(e);
            EXPECT_EQ(t.x, 1.0f);
            EXPECT_EQ(t.y, 2.0f);
            EXPECT_EQ(t.z, 3.0f);
            EXPECT_EQ(h.value, 50);
        }

        EXPECT_EQ(found_entities.size(), 1);
        EXPECT_EQ(found_entities[0], match);
    }

    // Test 2: a pool with active_size() == 0 (but size() > 0) makes the extraction empty,
    // regardless of which pool is picked as primary. This is the case that actually breaks
    // if active_size() weren't wired into the selection: the smallest-active-partition bound
    // must be 0, so the driving loop must never execute.
    {
        mgr.clear();

        for (int i = 0; i < 50; ++i)
        {
            entity e = mgr.create();
            mgr.add_component<transform>(e, transform{ static_cast<float>(i), 0.0f, 0.0f });
            mgr.deactivate(e);
        }

        for (int i = 0; i < 3; ++i)
        {
            entity e = mgr.create();
            mgr.add_component<health>(e, health{ i });
        }

        auto extracted = mgr.extract<transform, health>();
        EXPECT_EQ(extracted.begin(), extracted.end());

        int count = 0;
        for ([[maybe_unused]] auto [e, t, h] : extracted)
        {
            ++count;
        }
        EXPECT_EQ(count, 0);
    }
}

//==============================================================================
//                        Const Correctness
//==============================================================================

TEST_F(ExtractionTests, ConstCorrectness)
{
    entity e1 = mgr.create();
    mgr.add_component<transform>(e1, transform{ 1.0f, 2.0f, 3.0f });
    mgr.add_component<velocity>(e1, velocity{ 0.1f, 0.2f, 0.3f });

    entity e2 = mgr.create();
    mgr.add_component<transform>(e2, transform{ 4.0f, 5.0f, 6.0f });
    mgr.add_component<velocity>(e2, velocity{ 0.4f, 0.5f, 0.6f });

    // Test 1: Mixed const/mutable access
    {
        auto extracted = mgr.extract<transform, const velocity>();

        for (auto [e, t, v] : extracted)
        {
            // Can modify transform
            t.x += 10.0f;

            // Can read velocity (const reference)
            float speed = v.dx;
            EXPECT_TRUE(speed >= 0.0f);

            // Note: Uncommenting the line below should cause a compile error
            // v.dx = 1.0f;  // Error: v is const velocity&
        }

        // Verify transform was modified
        EXPECT_EQ(mgr.get_component<transform>(e1)->x, 11.0f);
        EXPECT_EQ(mgr.get_component<transform>(e2)->x, 14.0f);

        // Verify velocity was not modified
        EXPECT_EQ(mgr.get_component<velocity>(e1)->dx, 0.1f);
        EXPECT_EQ(mgr.get_component<velocity>(e2)->dx, 0.4f);
    }

    // Test 2: Const entities manager forces const components
    {
        const entities &const_mgr = mgr;
        auto extracted = const_mgr.extract<transform>();

        for (auto [e, t] : extracted)
        {
            // Can read transform
            float x = t.x;
            EXPECT_TRUE(x >= 0.0f);

            // Note: Uncommenting the line below should cause a compile error
            // t.x = 99.0f;  // Error: t is const transform&
        }

        static_assert(std::is_same_v<decltype(const_mgr.extract<transform>()), extraction<const transform>>);
    }

    // Test 3: Const entities with multiple components
    {
        const entities &const_mgr = mgr;
        auto extracted = const_mgr.extract<transform, velocity>();

        int count = 0;
        for (auto [e, t, v] : extracted)
        {
            // Can only read
            EXPECT_TRUE(t.x >= 0.0f);
            EXPECT_TRUE(v.dx >= 0.0f);
            ++count;

            // Note: These should cause compile errors
            // t.x = 1.0f;  // Error: const transform&
            // v.dx = 1.0f; // Error: const velocity&
        }
        EXPECT_EQ(count, 2);
    }
}

//==============================================================================
//                        Frozen Scenes
//==============================================================================

TEST_F(ExtractionTests, FrozenScenes)
{
    constexpr scene_id s1 = scene_id::test_scene1;
    constexpr scene_id s2 = scene_id::test_scene2;
    constexpr scene_id s3 = scene_id::test_scene3;

    // Test 1: extract_with_frozen() returns the same extraction type as extract()
    {
        const entities &const_mgr = mgr;

        static_assert(
            std::is_same_v<decltype(mgr.extract_with_frozen<transform>()), decltype(mgr.extract<transform>())>);
        static_assert(
            std::is_same_v<decltype(const_mgr.extract_with_frozen<transform>()), extraction<const transform>>);
        static_assert(std::is_same_v<decltype(const_mgr.extract_with_frozen<transform>()),
                                     decltype(const_mgr.extract<transform>())>);
    }

    // Test 2: the filter applies whichever pool drives the iteration
    {
        mgr.clear();

        entity f1 = mgr.create({}, s1);
        entity f2 = mgr.create({}, s1);
        entity v1 = mgr.create({}, s2);
        for (entity e : { f1, f2, v1 })
        {
            mgr.add_component<transform>(e, transform{ 1.0f, 0.0f, 0.0f });
            mgr.add_component<health>(e, health{ 10 });
        }
        mgr.set_scene_frozen(s1, true);

        // transform is the smaller pool
        for (int i = 0; i < 5; ++i)
            mgr.add_component<health>(mgr.create(), health{ i });

        EXPECT_EQ((entities_of(mgr.extract<transform, health>())), std::vector<entity>{ v1 });
        EXPECT_EQ((sorted(entities_of(mgr.extract_with_frozen<transform, health>()))), sorted({ f1, f2, v1 }));

        // velocity is the smallest pool and drives the iteration
        mgr.clear();
        f1 = mgr.create({}, s1);
        f2 = mgr.create({}, s1);
        v1 = mgr.create({}, s2);
        for (entity e : { f1, f2, v1 })
        {
            mgr.add_component<transform>(e, transform{ 1.0f, 0.0f, 0.0f });
            mgr.add_component<health>(e, health{ 10 });
        }
        mgr.set_scene_frozen(s1, true);
        for (int i = 0; i < 5; ++i)
            mgr.add_component<transform>(mgr.create(), transform{ 0.0f, 0.0f, 0.0f });
        for (entity e : { f1, f2, v1 })
            mgr.add_component<velocity>(e, velocity{ 0.0f, 0.0f, 0.0f });

        EXPECT_EQ((entities_of(mgr.extract<velocity, transform, health>())), std::vector<entity>{ v1 });
        EXPECT_EQ((sorted(entities_of(mgr.extract_with_frozen<velocity, transform, health>()))),
                  sorted({ f1, f2, v1 }));
    }

    // Test 3: frozen entities at the start, middle and end of the dense array are skipped
    {
        mgr.clear();

        entity f1 = mgr.create({}, s1);
        entity v1 = mgr.create({}, s2);
        entity f2 = mgr.create({}, s1);
        entity f3 = mgr.create({}, s1);
        entity v2 = mgr.create({}, s2);
        entity f4 = mgr.create({}, s1);
        for (entity e : { f1, v1, f2, f3, v2, f4 })
            mgr.add_component<transform>(e, transform{ 0.0f, 0.0f, 0.0f });

        mgr.set_scene_frozen(s1, true);
        EXPECT_EQ(sorted(entities_of(mgr.extract<transform>())), sorted({ v1, v2 }));

        mgr.set_scene_frozen(s2, true);
        auto view = mgr.extract<transform>();
        EXPECT_EQ(view.begin(), view.end());
        EXPECT_EQ(entities_of(mgr.extract_with_frozen<transform>()).size(), 6u);
    }

    // Test 4: the iterator lands on the next visible entity
    {
        mgr.clear();

        entity f1 = mgr.create({}, s1);
        entity v1 = mgr.create({}, s2);
        entity f2 = mgr.create({}, s1);
        entity f3 = mgr.create({}, s1);
        entity v2 = mgr.create({}, s2);
        entity f4 = mgr.create({}, s1);
        float x = 0.0f;
        for (entity e : { f1, v1, f2, f3, v2, f4 })
            mgr.add_component<transform>(e, transform{ x++, 0.0f, 0.0f });

        mgr.set_scene_frozen(s1, true);
        auto view = mgr.extract<transform>();

        auto it = view.begin();
        {
            auto [e, t] = *it;
            EXPECT_EQ(e, v1);
            EXPECT_EQ(t.x, 1.0f);
        }

        auto &ref = ++it;
        EXPECT_EQ(&ref, &it);
        {
            auto [e, t] = *it;
            EXPECT_EQ(e, v2);
            EXPECT_EQ(t.x, 4.0f);
        }
        ++it;
        EXPECT_EQ(it, view.end());

        it = view.begin();
        auto copy = it++;
        EXPECT_EQ(std::get<0>(*copy), v1);
        EXPECT_EQ(std::get<0>(*it), v2);

        int count = 0;
        for ([[maybe_unused]] auto [e, t] : view)
            ++count;
        EXPECT_EQ(count, 2);
    }

    // Test 5: with no scene_tag pool there is nothing to filter
    {
        mgr.clear();

        entity a = mgr.create();
        entity b = mgr.create();
        for (entity e : { a, b })
            mgr.add_component<transform>(e, transform{ 0.0f, 0.0f, 0.0f });
        mgr.set_scene_frozen(s1, true);

        EXPECT_EQ(sorted(entities_of(mgr.extract<transform>())), sorted({ a, b }));
        EXPECT_EQ(sorted(entities_of(mgr.extract_with_frozen<transform>())), sorted({ a, b }));
    }

    // Test 6: scenes frozen during the loop apply to the entities that come after
    {
        mgr.clear();

        entity g0 = mgr.create();
        entity a1 = mgr.create({}, s1);
        entity a2 = mgr.create({}, s1);
        entity b1 = mgr.create({}, s2);
        entity b2 = mgr.create({}, s2);
        entity c1 = mgr.create({}, s3);
        entity c2 = mgr.create({}, s3);
        entity g1 = mgr.create();
        for (entity e : { g0, a1, a2, b1, b2, c1, c2, g1 })
            mgr.add_component<transform>(e, transform{ 0.0f, 0.0f, 0.0f });

        // The extraction holds the frozen vector itself, not its buffer, so the list can grow
        // while the loop runs.
        auto view = mgr.extract<transform>();

        std::vector<entity> delivered;
        for ([[maybe_unused]] auto [e, t] : view)
        {
            delivered.push_back(e);
            if (e == g0)
                mgr.set_scene_frozen(s1, true);
            else if (e == b1)
                mgr.set_scene_frozen(s2, true);
            else if (e == c1)
                mgr.set_scene_frozen(s3, true);
        }
        EXPECT_EQ(delivered, (std::vector<entity>{ g0, b1, c1, g1 }));

        EXPECT_EQ(sorted(entities_of(view)), sorted({ g0, g1 }));

        // Unfreezing from the loop works the same way
        mgr.clear();
        g0 = mgr.create();
        a1 = mgr.create({}, s1);
        a2 = mgr.create({}, s1);
        for (entity e : { g0, a1, a2 })
            mgr.add_component<transform>(e, transform{ 0.0f, 0.0f, 0.0f });
        mgr.set_scene_frozen(s1, true);

        delivered.clear();
        for ([[maybe_unused]] auto [e, t] : mgr.extract<transform>())
        {
            delivered.push_back(e);
            if (e == g0) mgr.set_scene_frozen(s1, false);
        }
        EXPECT_EQ(delivered, (std::vector<entity>{ g0, a1, a2 }));
    }

    // Test 7: an extraction kept across freeze changes follows them
    {
        mgr.clear();

        entity g = mgr.create();
        entity a = mgr.create({}, s1);
        for (entity e : { g, a })
            mgr.add_component<transform>(e, transform{ 0.0f, 0.0f, 0.0f });

        auto view = mgr.extract<transform>();
        EXPECT_EQ(sorted(entities_of(view)), sorted({ g, a }));

        mgr.set_scene_frozen(s1, true);
        EXPECT_EQ(entities_of(view), std::vector<entity>{ g });

        mgr.set_scene_frozen(s1, false);
        EXPECT_EQ(sorted(entities_of(view)), sorted({ g, a }));
    }
}

//==============================================================================
//                        Iterator Protocol
//==============================================================================

TEST_F(ExtractionTests, IteratorProtocol)
{
    entity e1 = mgr.create();
    mgr.add_component<transform>(e1, transform{ 1.0f, 0.0f, 0.0f });

    entity e2 = mgr.create();
    mgr.add_component<transform>(e2, transform{ 2.0f, 0.0f, 0.0f });

    entity e3 = mgr.create();
    mgr.add_component<transform>(e3, transform{ 3.0f, 0.0f, 0.0f });

    auto extracted = mgr.extract<transform>();

    // Test 1: begin() != end() when entities exist
    EXPECT_NE(extracted.begin(), extracted.end());

    // Test 2: Prefix operator++ advances and returns reference
    {
        auto it = extracted.begin();
        auto &ref = ++it;
        EXPECT_EQ(&ref, &it);
    }

    // Test 3: Postfix operator++ advances and returns copy
    {
        auto it = extracted.begin();
        auto copy = it++;
        EXPECT_NE(it, copy); // Copy is different from advanced iterator
    }

    // Test 4: operator* returns correct tuple
    {
        auto it = extracted.begin();
        auto [e, t] = *it;

        EXPECT_TRUE(mgr.valid(e));
        EXPECT_TRUE(mgr.has_component<transform>(e));

        static_assert(std::is_same_v<decltype(e), entity>);
        static_assert(std::is_same_v<decltype(t), transform &>);
    }

    // Test 5: Iterator equality/inequality
    {
        auto it1 = extracted.begin();
        auto it2 = extracted.begin();
        auto it_end = extracted.end();

        EXPECT_EQ(it1, it2);
        EXPECT_NE(it1, it_end);
    }

    // Test 6: Range-for loop syntax works
    {
        std::vector<float> x_values;
        for (auto [e, t] : extracted)
        {
            x_values.push_back(t.x);
        }

        EXPECT_EQ(x_values.size(), 3);
        EXPECT_TRUE(test_utils::has(x_values, 1.0f));
        EXPECT_TRUE(test_utils::has(x_values, 2.0f));
        EXPECT_TRUE(test_utils::has(x_values, 3.0f));
    }

    // Test 7: Manual iteration with begin/end
    {
        int count = 0;
        for (auto it = extracted.begin(); it != extracted.end(); ++it)
        {
            auto [e, t] = *it;
            EXPECT_TRUE(mgr.valid(e));
            ++count;
        }
        EXPECT_EQ(count, 3);
    }

    // Test 8: Empty extraction has begin() == end()
    {
        mgr.clear();
        auto empty_extracted = mgr.extract<transform>();
        EXPECT_EQ(empty_extracted.begin(), empty_extracted.end());
    }
}

//==============================================================================
//                        Values Across Mixed Pools
//==============================================================================

TEST_F(ExtractionTests, ValuesAcrossMixedPools)
{
    constexpr scene_id s1 = scene_id::test_scene1;
    constexpr scene_id s2 = scene_id::test_scene2;

    // Pools are filled in different orders and some entities miss a component, so an entity sits at a
    // different place in each pool. Every value is built from the entity's number.
    std::vector<entity> all;
    for (int i = 0; i < 60; ++i)
        all.push_back(mgr.create({}, i % 5 == 0 ? s1 : s2));

    for (int i = 0; i < 60; ++i)
        mgr.add_component<transform>(all[i], transform{ static_cast<float>(i), 0.0f, 0.0f });
    for (int i = 59; i >= 0; --i)
        if (i % 4 != 0) mgr.add_component<velocity>(all[i], velocity{ static_cast<float>(i), 0.0f, 0.0f });
    for (int i = 30; i < 90; ++i)
        if (i % 3 != 0) mgr.add_component<health>(all[i % 60], health{ i % 60 });

    for (int i = 0; i < 60; i += 7)
        mgr.deactivate(all[i]);
    for (int i = 3; i < 60; i += 11)
        mgr.destroy(all[i]);
    mgr.set_scene_frozen(s1, true);

    std::vector<entity> expected_two, expected_two_with_frozen, expected_three;
    for (int i = 0; i < 60; ++i)
    {
        const bool alive = i % 7 != 0 && i % 11 != 3;
        const bool frozen = i % 5 == 0;
        if (!alive || i % 4 == 0) continue;

        expected_two_with_frozen.push_back(all[i]);
        if (!frozen) expected_two.push_back(all[i]);
        if (!frozen && i % 3 != 0) expected_three.push_back(all[i]);
    }

    // Test 1: two components
    {
        std::vector<entity> found;
        for (auto [e, t, v] : mgr.extract<transform, velocity>())
        {
            found.push_back(e);
            EXPECT_EQ(t, *mgr.get_component<transform>(e));
            EXPECT_EQ(v, *mgr.get_component<velocity>(e));
            EXPECT_EQ(all[static_cast<std::size_t>(t.x)], e);
            EXPECT_EQ(all[static_cast<std::size_t>(v.dx)], e);
        }
        EXPECT_EQ(sorted(found), sorted(expected_two));
    }

    // Test 2: two components, frozen entities included
    {
        std::vector<entity> found;
        for (auto [e, t, v] : mgr.extract_with_frozen<transform, velocity>())
        {
            found.push_back(e);
            EXPECT_EQ(all[static_cast<std::size_t>(t.x)], e);
            EXPECT_EQ(all[static_cast<std::size_t>(v.dx)], e);
        }
        EXPECT_EQ(sorted(found), sorted(expected_two_with_frozen));
    }

    // Test 3: three components
    {
        std::vector<entity> found;
        for (auto [e, t, v, h] : mgr.extract<transform, const velocity, health>())
        {
            found.push_back(e);
            EXPECT_EQ(all[static_cast<std::size_t>(t.x)], e);
            EXPECT_EQ(all[static_cast<std::size_t>(v.dx)], e);
            EXPECT_EQ(all[static_cast<std::size_t>(h.value)], e);
        }
        EXPECT_EQ(sorted(found), sorted(expected_three));
    }
}

//==============================================================================
//                        Changes During Iteration
//==============================================================================

TEST_F(ExtractionTests, AddComponentInsideLoop)
{
    std::vector<entity> all;
    for (int i = 0; i < 4; ++i)
        all.push_back(mgr.create());
    for (int i = 0; i < 4; ++i)
        mgr.add_component<transform>(all[i], transform{ static_cast<float>(i), 0.0f, 0.0f });
    for (int i = 3; i >= 0; --i)
        mgr.add_component<health>(all[i], health{ i });

    // Both pools reallocate during the first step, the later steps must read from the new place
    const transform *before = mgr.get_component<transform>(all[3]);
    std::vector<entity> found;
    for (auto [e, t, h] : mgr.extract<transform, health>())
    {
        found.push_back(e);
        EXPECT_EQ(all[static_cast<std::size_t>(t.x)], e);
        EXPECT_EQ(all[static_cast<std::size_t>(h.value)], e);

        if (found.size() > 1) continue;
        for (int i = 0; i < 1000; ++i)
        {
            entity other = mgr.create();
            mgr.add_component<transform>(other, transform{ -1.0f, 0.0f, 0.0f });
            mgr.add_component<health>(other, health{ -1 });
        }
    }

    EXPECT_NE(mgr.get_component<transform>(all[3]), before);
    EXPECT_EQ(sorted(found), sorted(all));
}

#ifdef NDEBUG
// Debug asserts on the first index past the shrunk pool
TEST_F(ExtractionTests, RemoveComponentInsideLoop)
{
    for (int i = 0; i < 10; ++i)
        mgr.add_component<health>(mgr.create(), health{ i });

    std::size_t count = 0;
    for ([[maybe_unused]] auto [e, h] : mgr.extract<health>())
    {
        mgr.remove_component<health>(e);
        ++count;
    }
    EXPECT_GT(count, 0u);
    EXPECT_EQ(entities_of(mgr.extract<health>()).size(), 10u - count);
}
#endif

//==============================================================================
//                        Const Components
//==============================================================================

TEST_F(ExtractionTests, ConstComponentsFromConstEntities)
{
    entity e = mgr.create();
    mgr.add_component<health>(e, health{ 7 });
    const entities &const_mgr = std::as_const(mgr);

    const auto check = [e](auto &&view)
    {
        int visited = 0;
        for (auto [found, hp] : view)
        {
            static_assert(std::is_same_v<decltype(hp), const health &>);
            EXPECT_EQ(found, e);
            EXPECT_EQ(hp.value, 7);
            ++visited;
        }
        EXPECT_EQ(visited, 1);
    };

    // Test 1: asked for as const T
    {
        check(const_mgr.extract<const health>());
        check(const_mgr.extract_with_frozen<const health>());
    }

    // Test 2: asked for as T
    {
        check(const_mgr.extract<health>());
        check(const_mgr.extract_with_frozen<health>());
    }
}

#ifndef NDEBUG
TEST_F(ExtractionTests, ReadingMovedComponentAsserts)
{
    std::vector<entity> all;
    for (int i = 0; i < 3; ++i)
    {
        all.push_back(mgr.create());
        mgr.add_component<health>(all.back(), health{ i });
    }

    // Test 1: deactivating another entity moves the current one
    {
        auto view = mgr.extract<health>();
        auto it = view.begin();
        ++it;
        ++it;
        mgr.deactivate(all[0]);
        EXPECT_DEATH(*it, "the current components were moved or removed");
    }

    // Test 2: adding to other entities reallocates the pool
    {
        auto view = mgr.extract<health>();
        auto it = view.begin();
        for (int i = 0; i < 1000; ++i)
            mgr.add_component<health>(mgr.create(), health{ i });
        EXPECT_DEATH(*it, "the current components were moved or removed");
    }

    // Test 3: the end iterator
    {
        auto view = mgr.extract<health>();
        EXPECT_DEATH(*view.end(), "the current components were moved or removed");
    }
}
#endif
