#include <gamecoe/component/transform.hpp>
#include <support/test_utils.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <gtest/gtest.h>
#include <testcoe.hpp>

using namespace gamecoe;
using namespace test_utils;

namespace
{
    // Checks the result the way it's used: parent * local has to face the target.
    void expect_looks_at(const components::transform &child, const glm::mat4 &parent, glm::vec3 target)
    {
        const glm::mat4 model = parent * child.local_matrix();
        const glm::vec3 own_position(model[3]);
        expect_vec3_near(glm::normalize(-glm::vec3(model[2])), glm::normalize(target - own_position), 1e-4f);
    }

    glm::vec3 world_up_of(const components::transform &child, const glm::mat4 &parent)
    {
        return glm::normalize(glm::vec3((parent * child.local_matrix())[1]));
    }
} // namespace

//==============================================================================
//                 TransformTests - transform component tests
//==============================================================================

TESTCOE_DESCRIBE_SUITE(TransformTests, "Transform component tests");
class TransformTests : public ::testing::Test
{
protected:
    components::transform t;
};

//==============================================================================
//                        Default Construction
//==============================================================================

TEST_F(TransformTests, DefaultConstruction)
{
    // Test 1: Default position, rotation, scale
    {
        expect_vec3_near(t.position, glm::vec3(0.0f, 0.0f, 0.0f));
        expect_quat_near(t.rotation, glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
        expect_vec3_near(t.scale, glm::vec3(1.0f, 1.0f, 1.0f));
    }
}

//==============================================================================
//                        Matrix Composition
//==============================================================================

TEST_F(TransformTests, MatrixComposition)
{
    float rotation_angle = glm::radians(90.0f);
    glm::vec3 rotation_axis(0.0f, 1.0f, 0.0f);

    t.position = glm::vec3(1.0f, 2.0f, 3.0f);
    t.rotation = glm::angleAxis(rotation_angle, rotation_axis);
    t.scale = glm::vec3(2.0f, 1.0f, 0.5f);

    // Test 1: translation_matrix() - identity with translation column set
    {
        glm::mat4 expected = glm::translate(glm::mat4(1.0f), t.position);
        expect_mat4_near(t.translation_matrix(), expected);
    }

    // Test 2: rotation_matrix() - matches independently-derived axis-angle rotation matrix
    {
        glm::mat4 expected = glm::rotate(glm::mat4(1.0f), rotation_angle, rotation_axis);
        expect_mat4_near(t.rotation_matrix(), expected);
    }

    // Test 3: scale_matrix() - identity with diagonal set to scale components
    {
        glm::mat4 expected = glm::scale(glm::mat4(1.0f), t.scale);
        expect_mat4_near(t.scale_matrix(), expected);
    }

    // Test 4: local_matrix() equals the naive translation * rotation * scale composition
    {
        glm::mat4 expected = t.translation_matrix() * t.rotation_matrix() * t.scale_matrix();
        expect_mat4_near(t.local_matrix(), expected);
    }
}

//==============================================================================
//                        Direction Vectors
//==============================================================================

TEST_F(TransformTests, DirectionVectors)
{
    // Test 1: Default (identity) rotation
    {
        expect_vec3_near(t.forward(), glm::vec3(0.0f, 0.0f, -1.0f));
        expect_vec3_near(t.right(), glm::vec3(1.0f, 0.0f, 0.0f));
        expect_vec3_near(t.up(), glm::vec3(0.0f, 1.0f, 0.0f));
    }

    // Test 2: Known 90-degree rotation around Y
    {
        // Expected value is hardcoded, not derived from forward()'s formula.
        t.rotation = glm::angleAxis(glm::radians(90.0f), glm::vec3(0.0f, 1.0f, 0.0f));

        expect_vec3_near(t.forward(), glm::vec3(-1.0f, 0.0f, 0.0f)); // right-handed: -Z rotated +90 about Y -> -X
    }
}

//==============================================================================
//                        Euler Rotation
//==============================================================================

TEST_F(TransformTests, EulerRotation)
{
    // Test 1: Pure single-axis (X) rotation round-trips through euler_rotation()
    {
        glm::vec3 euler(glm::radians(30.0f), 0.0f, 0.0f);
        t.rotation = glm::quat(euler);

        expect_vec3_near(t.euler_rotation(), euler);
    }
}

//==============================================================================
//                        Translate
//==============================================================================

TEST_F(TransformTests, Translate)
{
    // Test 1: Single translate() call offsets position
    {
        t.position = glm::vec3(1.0f, 2.0f, 3.0f);
        t.translate(glm::vec3(1.0f, 1.0f, 1.0f));

        expect_vec3_near(t.position, glm::vec3(2.0f, 3.0f, 4.0f));
    }

    // Test 2: Successive translate() calls accumulate, not overwrite
    {
        t.translate(glm::vec3(0.5f, -1.0f, 2.0f));

        expect_vec3_near(t.position, glm::vec3(2.5f, 2.0f, 6.0f));
    }
}

//==============================================================================
//              rotate() vs rotate_around() Composition Order
//==============================================================================

TEST_F(TransformTests, RotateCompositionOrder)
{
    glm::quat initial_rotation = glm::angleAxis(glm::radians(45.0f), glm::vec3(0.0f, 1.0f, 0.0f));

    // Test 1: rotate_around() post-multiplies (intrinsic rotation)
    {
        t.rotation = initial_rotation;

        glm::vec3 axis(1.0f, 0.0f, 0.0f);
        float angle = glm::radians(30.0f);

        t.rotate_around(axis, angle);

        glm::quat delta = glm::angleAxis(angle, glm::normalize(axis));
        glm::quat post_multiply_expected = initial_rotation * delta;
        glm::quat pre_multiply_wrong = delta * initial_rotation;

        // The two candidates must differ, otherwise this test can't tell the right order from the
        // wrong one.
        EXPECT_FALSE(quat_near(post_multiply_expected, pre_multiply_wrong));

        expect_quat_near(t.rotation, post_multiply_expected);
    }

    // Test 2: rotate() pre-multiplies (extrinsic rotation) - mirror check
    {
        t.rotation = initial_rotation;

        glm::vec3 euler_offset(glm::radians(20.0f), 0.0f, 0.0f);

        t.rotate(euler_offset);

        glm::quat delta = glm::quat(euler_offset);
        glm::quat pre_multiply_expected = delta * initial_rotation;
        glm::quat post_multiply_wrong = initial_rotation * delta;

        EXPECT_FALSE(quat_near(pre_multiply_expected, post_multiply_wrong));

        expect_quat_near(t.rotation, pre_multiply_expected);
    }
}

//==============================================================================
//                        Look At
//==============================================================================

TEST_F(TransformTests, LookAt)
{
    // Test 1: no parent, faces the target and stays upright
    {
        t = {};
        t.position = glm::vec3(1.0f, 2.0f, 3.0f);
        glm::vec3 target(4.0f, 2.0f, -1.0f);

        t.look_at(target);

        expect_looks_at(t, glm::mat4(1.0f), target);
        expect_vec3_near(t.up(), glm::vec3(0.0f, 1.0f, 0.0f));
    }

    // Test 2: custom up
    {
        t = {};
        t.look_at(glm::vec3(0.0f, 0.0f, -5.0f), glm::vec3(3.0f, 0.0f, 0.0f));

        expect_looks_at(t, glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, -5.0f));
        expect_vec3_near(t.up(), glm::vec3(1.0f, 0.0f, 0.0f));
    }

    // Test 3: target equal to own position leaves the rotation as it was
    {
        t = {};
        t.position = glm::vec3(1.0f, 2.0f, 3.0f);
        t.rotation = glm::angleAxis(glm::radians(30.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        glm::quat before = t.rotation;

        t.look_at(t.position);

        expect_quat_near(t.rotation, before);
    }

    // Test 4: up parallel, almost parallel, or zero still gives a valid rotation
    {
        struct up_case
        {
            glm::vec3 target;
            glm::vec3 up;
        };
        const up_case cases[] = {
            { { 0.0f, 5.0f, 0.0f }, { 0.0f, 1.0f, 0.0f } },
            { { 0.0f, -5.0f, 0.0f }, { 0.0f, 1.0f, 0.0f } },
            { { 0.001f, 5.0f, 0.0f }, { 0.0f, 1.0f, 0.0f } },
            { { 1.0f, 2.0f, 3.0f }, { 0.0f, 0.0f, 0.0f } },
        };

        for (const up_case &c : cases)
        {
            t = {};
            t.look_at(c.target, c.up);

            EXPECT_NEAR(glm::length(t.rotation), 1.0f, 1e-5f);
            expect_looks_at(t, glm::mat4(1.0f), c.target);
        }
    }
}

//==============================================================================
//                        Look At With A Parent
//==============================================================================

TEST_F(TransformTests, LookAtWithParent)
{
    const glm::vec3 world_up(0.0f, 1.0f, 0.0f);
    const glm::vec3 target(4.0f, 3.0f, -2.0f);
    const glm::mat4 identity(1.0f);

    // Test 1: rotated parent. Leaving out the parent matrix gives a different, wrong rotation
    {
        glm::mat4 parent = glm::translate(identity, glm::vec3(2.0f, 0.0f, 0.0f));
        parent = glm::rotate(parent, glm::radians(90.0f), world_up);
        t = {};
        t.position = glm::vec3(1.0f, 0.0f, 0.0f);
        components::transform without_parent = t;

        t.look_at(target, world_up, parent);
        without_parent.look_at(target, world_up);

        EXPECT_FALSE(quat_near(t.rotation, without_parent.rotation));
        expect_looks_at(t, parent, target);
    }

    // Test 2: flipped, squashed and very large or small parents
    {
        const glm::mat4 parents[] = {
            glm::rotate(glm::scale(identity, glm::vec3(-1.0f, 1.0f, 1.0f)), glm::radians(30.0f), world_up),
            glm::rotate(glm::scale(identity, glm::vec3(1.0f, 0.2f, 1.0f)), glm::radians(30.0f),
                        glm::vec3(0.0f, 0.0f, 1.0f)),
            glm::scale(identity, glm::vec3(1000.0f)),
            glm::scale(identity, glm::vec3(0.001f)),
        };

        for (const glm::mat4 &parent : parents)
        {
            t = {};
            t.position = glm::vec3(0.5f, 0.0f, 0.0f);

            t.look_at(target, world_up, parent);

            expect_looks_at(t, parent, target);
            EXPECT_GT(glm::dot(world_up_of(t, parent), world_up), 0.0f);
        }
    }

    // Test 3: zero-scaled parent leaves the rotation as it was
    {
        t = {};
        t.rotation = glm::angleAxis(glm::radians(30.0f), world_up);
        glm::quat before = t.rotation;

        t.look_at(target, world_up, glm::scale(identity, glm::vec3(0.0f, 1.0f, 1.0f)));

        expect_quat_near(t.rotation, before);
    }

    // Test 4: a wide flat parent brings up and the direction close in parent space, the child stays upright
    {
        const glm::mat4 parent = glm::scale(identity, glm::vec3(100.0f, 1.0f, 100.0f));
        const glm::vec3 high_target(2.5f, 4.330127f, 0.0f); // 60 degrees above the horizon
        t = {};

        t.look_at(high_target, world_up, parent);

        expect_looks_at(t, parent, high_target);
        const glm::vec3 up = world_up_of(t, parent);
        EXPECT_NEAR(glm::dot(up, glm::normalize(glm::cross(high_target, world_up))), 0.0f, 1e-4f);
        EXPECT_GT(up.y, 0.0f);
    }
}
