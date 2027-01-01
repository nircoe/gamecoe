#include <gamecoe/component/camera.hpp>
#include <gamecoe/component/camera_matrices.hpp>
#include <gamecoe/component/parent_child.hpp>
#include <gamecoe/component/scene_tag.hpp>
#include <gamecoe/component/transform.hpp>
#include <gamecoe/entity/command_buffer.hpp>
#include <gamecoe/entity/entities.hpp>
#include <support/test_utils.hpp>
#include <glm/glm.hpp>
#include <gtest/gtest.h>
#include <testcoe.hpp>
#include <vector>

using namespace gamecoe;
using namespace test_utils;

//==============================================================================
//                    Test Component Types
//==============================================================================

struct tag
{
    int value;
};

struct follow_target
{
    entity target;
};

//==============================================================================
//                    CommandBufferTests - Command buffer tests
//==============================================================================

TESTCOE_DESCRIBE_SUITE(CommandBufferTests, "Command buffer tests");
class CommandBufferTests : public ::testing::Test
{
protected:
    entities mgr;
    command_buffer buf;
};

//==============================================================================
//                        Spawn And Flush
//==============================================================================

TEST_F(CommandBufferTests, SpawnAndFlush)
{
    // Test 1: nothing exists until flush
    {
        buf.spawn();
        EXPECT_EQ(mgr.size(), 0);
        buf.clear();
    }

    // Test 2: spawn with explicit transform flushes to an entity with that transform
    {
        components::transform t;
        t.position = glm::vec3(1.0f, 2.0f, 3.0f);
        t.rotation = glm::angleAxis(0.5f, glm::vec3(0.0f, 1.0f, 0.0f));
        t.scale = glm::vec3(2.0f, 2.0f, 2.0f);

        buf.spawn(t);
        buf.flush(mgr);

        entity e = entity::invalid();
        ASSERT_NO_FATAL_FAILURE(sole_entity(mgr, e));

        expect_vec3_near(mgr.transform(e)->position, t.position);
        expect_quat_near(mgr.transform(e)->rotation, t.rotation);
        expect_vec3_near(mgr.transform(e)->scale, t.scale);
    }

    // Test 3: spawn with no args flushes to a default-constructed transform
    {
        mgr.clear();
        buf.spawn();
        buf.flush(mgr);

        entity e = entity::invalid();
        ASSERT_NO_FATAL_FAILURE(sole_entity(mgr, e));

        expect_vec3_near(mgr.transform(e)->position, glm::vec3(0.0f));
        expect_quat_near(mgr.transform(e)->rotation, glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
        expect_vec3_near(mgr.transform(e)->scale, glm::vec3(1.0f));
    }

    // Test 4: plain add<T> roundtrips a local test component onto the flushed entity
    {
        mgr.clear();
        command_buffer::placeholder p = buf.spawn();
        buf.add<tag>(p, tag{ 42 });
        buf.flush(mgr);

        entity e = entity::invalid();
        ASSERT_NO_FATAL_FAILURE(sole_entity(mgr, e));

        ASSERT_TRUE(mgr.has_component<tag>(e));
        EXPECT_EQ(mgr.get_component<tag>(e)->value, 42);
    }

    // Test 5: buffer is empty after flush; a second flush creates nothing new
    {
        mgr.clear();
        buf.spawn();
        buf.flush(mgr);

        EXPECT_TRUE(buf.empty());
        EXPECT_EQ(mgr.size(), 1);

        buf.flush(mgr);
        EXPECT_EQ(mgr.size(), 1);
    }
}

//==============================================================================
//                        Flush Reentrancy
//==============================================================================

TEST_F(CommandBufferTests, FlushReentrantCommandAppendIsSafe)
{
    // Regression: a queued command that appends another command to the same buffer
    // mid-flush must not invalidate flush()'s own iteration over m_commands.
    command_buffer::placeholder p = buf.spawn();
    buf.add(p, [this, p](const command_buffer::resolver &)
    {
        buf.add(p, tag{ 2 });
        return tag{ 1 };
    });

    buf.flush(mgr);

    entity e = entity::invalid();
    ASSERT_NO_FATAL_FAILURE(sole_entity(mgr, e));
    ASSERT_TRUE(mgr.has_component<tag>(e));
    EXPECT_EQ(mgr.get_component<tag>(e)->value, 2);
}

//==============================================================================
//                        Scene Tagging
//==============================================================================

TEST_F(CommandBufferTests, SceneTagging)
{
    // Test 1: flush with a scene stamps scene_tag on the created entity
    {
        buf.spawn();
        buf.flush(mgr, scene_id{ 1 });

        entity e = entity::invalid();
        ASSERT_NO_FATAL_FAILURE(sole_entity(mgr, e));

        ASSERT_TRUE(mgr.has_component<components::scene_tag>(e));
        EXPECT_EQ(mgr.get_component<components::scene_tag>(e)->id, scene_id{ 1 });
    }

    // Test 2: flush with no scene leaves the entity untagged - default is global
    {
        mgr.clear();
        buf.spawn();
        buf.flush(mgr);

        entity e = entity::invalid();
        ASSERT_NO_FATAL_FAILURE(sole_entity(mgr, e));

        EXPECT_FALSE(mgr.has_component<components::scene_tag>(e));
    }

    // Test 3: flushing into a paused scene creates the entity inactive, still tagged
    {
        mgr.clear();
        mgr.set_scene_paused(scene_id{ 1 }, true);
        buf.spawn();
        buf.flush(mgr, scene_id{ 1 });

        entity e = entity::invalid();
        ASSERT_NO_FATAL_FAILURE(sole_entity(mgr, e));

        EXPECT_FALSE(mgr.is_active(e));
        ASSERT_TRUE(mgr.has_component<components::scene_tag>(e));
        EXPECT_EQ(mgr.get_component<components::scene_tag>(e)->id, scene_id{ 1 });
    }

    // Test 4: buffered add and set_parent flushed into a paused scene stay inactive until it resumes
    {
        mgr.clear();
        mgr.set_scene_paused(scene_id{ 1 }, true);
        command_buffer::placeholder p_child = buf.spawn();
        command_buffer::placeholder p_parent = buf.spawn();
        buf.add<tag>(p_child, tag{ 1 });
        buf.set_parent(p_child, p_parent);
        buf.flush(mgr, scene_id{ 1 });

        ASSERT_EQ(mgr.size(), 2);
        entity child = entity::invalid();
        mgr.for_each_all<tag>([&child](entity ent, const tag &) { child = ent; });
        ASSERT_NE(child, entity::invalid());
        entity parent = mgr.get_component<components::parent>(child)->handle;

        EXPECT_FALSE(mgr.is_active(child));
        EXPECT_FALSE(mgr.is_active(parent));
        bool found = false;
        for ([[maybe_unused]] auto [ent, tag] : mgr.extract<tag>())
            found = true;
        EXPECT_FALSE(found);

        mgr.set_scene_paused(scene_id{ 1 }, false);

        EXPECT_TRUE(mgr.is_active(child));
        EXPECT_TRUE(mgr.is_active(parent));
        for (auto [ent, tag] : mgr.extract<tag>())
        {
            EXPECT_EQ(ent, child);
            EXPECT_EQ(tag.value, 1);
            found = true;
        }
        EXPECT_TRUE(found);
    }
}

//==============================================================================
//                        Callable Resolution
//==============================================================================

TEST_F(CommandBufferTests, CallableResolution)
{
    // Test 1: callable add<T> resolves a placeholder to a real entity reference
    {
        mgr.clear();
        command_buffer::placeholder p_a = buf.spawn();
        command_buffer::placeholder p_b = buf.spawn();
        buf.add(p_a, [=](const command_buffer::resolver &r) { return follow_target{ r.resolve(p_b) }; });
        buf.flush(mgr);

        ASSERT_EQ(mgr.size(), 2);
        std::vector<entity> entities_list;
        mgr.for_each<components::transform>(
            [&entities_list]([[maybe_unused]] entity ent, [[maybe_unused]] const components::transform &tr)
        { entities_list.push_back(ent); });

        // Identify entity_a (has follow_target) and entity_b (doesn't)
        entity entity_a = entity::invalid();
        entity entity_b = entity::invalid();
        for (entity e : entities_list)
        {
            if (mgr.has_component<follow_target>(e))
                entity_a = e;
            else
                entity_b = e;
        }

        ASSERT_TRUE(mgr.has_component<follow_target>(entity_a));
        EXPECT_EQ(mgr.get_component<follow_target>(entity_a)->target, entity_b);
        EXPECT_NE(mgr.get_component<follow_target>(entity_a)->target, entity::invalid());

        // buf.add<components::parent>(p_a, components::parent{}); // compile error: hierarchy components are managed
    }
}

//==============================================================================
//                        Buffered Set Parent
//==============================================================================

TEST_F(CommandBufferTests, BufferedSetParent)
{
    // Test 1: buffered set_parent applies bidirectionally at flush via entities::set_parent()
    {
        mgr.clear();
        command_buffer::placeholder p_child = buf.spawn();
        command_buffer::placeholder p_parent = buf.spawn();
        buf.add<tag>(p_child, tag{ 1 });
        buf.add<tag>(p_parent, tag{ 2 });
        buf.set_parent(p_child, p_parent);
        buf.flush(mgr);

        ASSERT_EQ(mgr.size(), 2);

        entity real_child = entity::invalid();
        entity real_parent = entity::invalid();
        mgr.for_each<tag>([&real_child, &real_parent](entity ent, const tag &tag)
        {
            if (tag.value == 1)
                real_child = ent;
            else if (tag.value == 2)
                real_parent = ent;
        });

        ASSERT_NE(real_child, entity::invalid());
        ASSERT_NE(real_parent, entity::invalid());

        ASSERT_TRUE(mgr.has_component<components::parent>(real_child));
        EXPECT_EQ(mgr.get_component<components::parent>(real_child)->handle, real_parent);

        ASSERT_TRUE(mgr.has_component<components::children>(real_parent));
        const std::vector<entity> &handles = mgr.get_component<components::children>(real_parent)->handles;
        ASSERT_EQ(handles.size(), 1);
        EXPECT_EQ(handles[0], real_child);
    }

    // Test 2: multiple set_parent calls on the same parent accumulate in buffered order, interleaved with an unrelated
    // add()
    {
        mgr.clear();
        command_buffer::placeholder p_parent = buf.spawn();
        command_buffer::placeholder p_child1 = buf.spawn();
        command_buffer::placeholder p_child2 = buf.spawn();
        command_buffer::placeholder p_child3 = buf.spawn();
        command_buffer::placeholder p_other = buf.spawn();

        buf.add<tag>(p_parent, tag{ 0 });
        buf.add<tag>(p_child1, tag{ 1 });
        buf.add<tag>(p_child2, tag{ 2 });
        buf.add<tag>(p_child3, tag{ 3 });

        buf.set_parent(p_child1, p_parent);
        buf.add<tag>(p_other, tag{ 99 });
        buf.set_parent(p_child2, p_parent);
        buf.set_parent(p_child3, p_parent);

        buf.flush(mgr);

        ASSERT_EQ(mgr.size(), 5);

        entity real_parent = entity::invalid();
        entity real_child1 = entity::invalid();
        entity real_child2 = entity::invalid();
        entity real_child3 = entity::invalid();
        mgr.for_each<tag>([&real_parent, &real_child1, &real_child2, &real_child3](entity ent, const tag &tag)
        {
            if (tag.value == 0)
                real_parent = ent;
            else if (tag.value == 1)
                real_child1 = ent;
            else if (tag.value == 2)
                real_child2 = ent;
            else if (tag.value == 3)
                real_child3 = ent;
        });

        ASSERT_NE(real_parent, entity::invalid());
        ASSERT_NE(real_child1, entity::invalid());
        ASSERT_NE(real_child2, entity::invalid());
        ASSERT_NE(real_child3, entity::invalid());

        ASSERT_TRUE(mgr.has_component<components::children>(real_parent));
        const std::vector<entity> &handles = mgr.get_component<components::children>(real_parent)->handles;
        ASSERT_EQ(handles.size(), 3);
        EXPECT_EQ(handles[0], real_child1);
        EXPECT_EQ(handles[1], real_child2);
        EXPECT_EQ(handles[2], real_child3);
    }
}

//==============================================================================
//                        Camera Pairing
//==============================================================================

TEST_F(CommandBufferTests, CameraPairing)
{
    const components::camera_matrices custom{ glm::mat4(2.0f), glm::mat4(3.0f) };
    entity e = entity::invalid();

    // Test 1: a buffered camera has both components after flush
    {
        command_buffer::placeholder p = buf.spawn();
        buf.add(p, components::camera{});
        buf.flush(mgr);

        ASSERT_NO_FATAL_FAILURE(sole_entity(mgr, e));
        EXPECT_TRUE(mgr.has_component<components::camera>(e));
        ASSERT_TRUE(mgr.has_component<components::camera_matrices>(e));
        expect_mat4_near(mgr.get_component<components::camera_matrices>(e)->view, glm::mat4(1.0f));
    }

    // Test 2: camera_matrices queued before the camera keeps its values
    {
        mgr.clear();
        command_buffer::placeholder p = buf.spawn();
        buf.add(p, custom);
        buf.add(p, components::camera{});
        buf.flush(mgr);

        ASSERT_NO_FATAL_FAILURE(sole_entity(mgr, e));
        EXPECT_TRUE(mgr.has_component<components::camera>(e));
        ASSERT_TRUE(mgr.has_component<components::camera_matrices>(e));
        expect_mat4_near(mgr.get_component<components::camera_matrices>(e)->view, custom.view);
    }

    // Test 3: and the same when it is queued after the camera
    {
        mgr.clear();
        command_buffer::placeholder p = buf.spawn();
        buf.add(p, components::camera{});
        buf.add(p, custom);
        buf.flush(mgr);

        ASSERT_NO_FATAL_FAILURE(sole_entity(mgr, e));
        EXPECT_TRUE(mgr.has_component<components::camera>(e));
        ASSERT_TRUE(mgr.has_component<components::camera_matrices>(e));
        expect_mat4_near(mgr.get_component<components::camera_matrices>(e)->view, custom.view);
    }
}
