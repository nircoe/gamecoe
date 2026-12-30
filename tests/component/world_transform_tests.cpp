#include <gamecoe/component/transform.hpp>
#include <gamecoe/component/world_transform.hpp>
#include <support/test_utils.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <gtest/gtest.h>
#include <testcoe.hpp>

using namespace gamecoe;
using namespace test_utils;

namespace
{
    components::world_transform world_of(const components::transform &t)
    {
        return components::world_transform{ t.local_matrix() };
    }
} // namespace

//==============================================================================
//             WorldTransformTests - world transform component tests
//==============================================================================

TESTCOE_DESCRIBE_SUITE(WorldTransformTests, "World transform component tests");
class WorldTransformTests : public ::testing::Test
{
protected:
    components::transform t;

    void SetUp() override
    {
        t.position = glm::vec3(1.0f, 2.0f, 3.0f);
        t.rotation = glm::angleAxis(glm::radians(30.0f), glm::normalize(glm::vec3(1.0f, 1.0f, 0.0f)));
        t.scale = glm::vec3(2.0f, 3.0f, 4.0f);
    }
};

//==============================================================================
//                        Decomposition
//==============================================================================

TEST_F(WorldTransformTests, Decomposition)
{
    // Test 1: default is the identity
    {
        components::world_transform world;

        expect_vec3_near(world.position(), glm::vec3(0.0f));
        expect_vec3_near(world.scale(), glm::vec3(1.0f));
        expect_quat_near(world.rotation(), glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
    }

    // Test 2: position, scale and rotation come back from the matrix
    {
        components::world_transform world = world_of(t);

        expect_vec3_near(world.position(), t.position);
        expect_vec3_near(world.scale(), t.scale);
        expect_quat_near(world.rotation(), t.rotation);
    }

    // Test 3: a flip on x reads back as is
    {
        components::transform flipped = t;
        flipped.scale.x = -flipped.scale.x;
        components::world_transform world = world_of(flipped);

        expect_vec3_near(world.scale(), flipped.scale);
        expect_quat_near(world.rotation(), flipped.rotation);
    }

    // Test 4: a flip on y reads back as a flip on x, and still rebuilds the same matrix
    {
        components::transform flipped = t;
        flipped.scale.y = -flipped.scale.y;
        components::world_transform world = world_of(flipped);

        expect_vec3_near(world.scale(), glm::vec3(-2.0f, 3.0f, 4.0f));

        components::transform rebuilt{ world.position(), world.rotation(), world.scale() };
        expect_mat4_near(rebuilt.local_matrix(), world.model_matrix);
    }

    // Test 5: rotated child of a squashed parent still gives a unit rotation
    {
        components::transform parent;
        parent.scale = glm::vec3(1.0f, 0.2f, 1.0f);
        components::transform child;
        child.rotation = glm::angleAxis(glm::radians(45.0f), glm::vec3(0.0f, 0.0f, 1.0f));
        components::world_transform world{ parent.local_matrix() * child.local_matrix() };

        EXPECT_NEAR(glm::length(world.rotation()), 1.0f, 1e-5f);
    }
}

//==============================================================================
//                        Direction Vectors
//==============================================================================

TEST_F(WorldTransformTests, DirectionVectors)
{
    components::transform turned;
    turned.rotation = glm::angleAxis(glm::radians(90.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    turned.scale = glm::vec3(2.0f, 3.0f, 4.0f);

    // Test 1: unit length whatever the scale is
    {
        components::world_transform world = world_of(turned);

        expect_vec3_near(world.forward(), glm::vec3(-1.0f, 0.0f, 0.0f));
        expect_vec3_near(world.right(), glm::vec3(0.0f, 0.0f, -1.0f));
        expect_vec3_near(world.up(), glm::vec3(0.0f, 1.0f, 0.0f));
    }

    // Test 2: a flip on x mirrors right only
    {
        components::transform flipped = turned;
        flipped.scale.x = -flipped.scale.x;
        components::world_transform world = world_of(flipped);

        expect_vec3_near(world.forward(), glm::vec3(-1.0f, 0.0f, 0.0f));
        expect_vec3_near(world.right(), glm::vec3(0.0f, 0.0f, 1.0f));
        expect_vec3_near(world.up(), glm::vec3(0.0f, 1.0f, 0.0f));
    }

    // Test 3: zero-length columns give the default axes
    {
        components::transform collapsed = turned;
        collapsed.scale = glm::vec3(0.0f);
        components::world_transform world = world_of(collapsed);

        expect_vec3_near(world.forward(), glm::vec3(0.0f, 0.0f, -1.0f));
        expect_vec3_near(world.right(), glm::vec3(1.0f, 0.0f, 0.0f));
        expect_vec3_near(world.up(), glm::vec3(0.0f, 1.0f, 0.0f));
    }
}

//==============================================================================
//                        Inverse Matrix
//==============================================================================

TEST_F(WorldTransformTests, InverseModelMatrix)
{
    // Test 1: inverse times matrix is the identity
    {
        components::world_transform world = world_of(t);

        expect_mat4_near(world.inverse_model_matrix() * world.model_matrix, glm::mat4(1.0f));
    }

    // Test 2: a very small uniform scale still inverts
    {
        components::transform tiny = t;
        tiny.scale = glm::vec3(0.001f);
        components::world_transform world = world_of(tiny);

        expect_mat4_near(world.inverse_model_matrix() * world.model_matrix, glm::mat4(1.0f), 1e-3f);
    }

    // Test 3: a zero scale axis gives the identity for both inverse and rotation
    {
        components::transform flat = t;
        flat.scale.x = 0.0f;
        components::world_transform world = world_of(flat);

        expect_mat4_near(world.inverse_model_matrix(), glm::mat4(1.0f));
        expect_quat_near(world.rotation(), glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
    }
}
