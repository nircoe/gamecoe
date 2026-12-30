#include <gamecoe/component/transform.hpp>
#include <gamecoe/utils/collision.hpp>
#include <gamecoe/utils/shape.hpp>
#include <support/test_utils.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <gtest/gtest.h>
#include <testcoe.hpp>
#include <cmath>
#include <limits>
#include <optional>

using namespace gamecoe;
using namespace test_utils;

namespace
{
    components::transform placed_at(glm::vec2 position, glm::vec2 size = glm::vec2(1.0f), float degrees = 0.0f)
    {
        components::transform t = rotated_at(glm::vec3(position, 0.0f), degrees, { 0.0f, 0.0f, 1.0f });
        t.scale = glm::vec3(size, 1.0f);
        return t;
    }

    std::optional<collision::contact> contact_of(shape a,
                                                 const components::transform &a_transform,
                                                 shape b,
                                                 const components::transform &b_transform)
    {
        return collision::find_contact(a, a_transform.local_matrix(), b, b_transform.local_matrix());
    }

    void expect_exact(const std::optional<collision::contact> &actual, glm::vec2 normal, float depth)
    {
        ASSERT_TRUE(actual.has_value());
        EXPECT_EQ(actual->normal.x, normal.x);
        EXPECT_EQ(actual->normal.y, normal.y);
        EXPECT_EQ(actual->normal.z, 0.0f);
        EXPECT_EQ(actual->depth, depth);
    }

    void expect_near(const std::optional<collision::contact> &actual, glm::vec2 normal, float depth)
    {
        ASSERT_TRUE(actual.has_value());
        expect_vec3_near(actual->normal, glm::vec3(normal, 0.0f));
        EXPECT_NEAR(actual->depth, depth, 1e-5f);
    }

    void expect_push_separates(shape a,
                               components::transform a_transform,
                               shape b,
                               const components::transform &b_transform)
    {
        const std::optional<collision::contact> found = contact_of(a, a_transform, b, b_transform);
        ASSERT_TRUE(found.has_value());

        const float z = a_transform.position.z;
        a_transform.position += found->normal * (found->depth + 0.001f);

        EXPECT_EQ(a_transform.position.z, z);
        EXPECT_FALSE(contact_of(a, a_transform, b, b_transform).has_value());
    }
} // namespace

//==============================================================================
//                  CollisionTests - 2D shape contact tests
//==============================================================================

TESTCOE_DESCRIBE_SUITE(CollisionTests, "2D shape contact tests");
class CollisionTests : public ::testing::Test
{
protected:
    const components::transform unit = placed_at({ 0.0f, 0.0f }, { 2.0f, 2.0f });

    const components::transform side_rectangle = placed_at({ 0.9f, 0.5f });
};

//==============================================================================
//                        Overlap
//==============================================================================

TEST_F(CollisionTests, RectangleRectangle)
{
    // Test 1: overlap, both orders
    {
        const components::transform other = placed_at({ 1.5f, 0.0f }, { 2.0f, 2.0f });

        expect_exact(contact_of(shape::rectangle, unit, shape::rectangle, other), { -1.0f, 0.0f }, 0.5f);
        expect_exact(contact_of(shape::rectangle, other, shape::rectangle, unit), { 1.0f, 0.0f }, 0.5f);
    }

    // Test 2: far apart
    {
        const components::transform other = placed_at({ 10.0f, 0.0f }, { 2.0f, 2.0f });

        EXPECT_FALSE(contact_of(shape::rectangle, unit, shape::rectangle, other).has_value());
    }

    // Test 3: very small shapes still touch
    {
        const components::transform small = placed_at({ 0.0f, 0.0f }, { 0.001f, 0.001f });
        const components::transform other = placed_at({ 0.0005f, 0.0f }, { 0.001f, 0.001f });

        expect_near(contact_of(shape::rectangle, small, shape::rectangle, other), { -1.0f, 0.0f }, 0.0005f);
    }
}

TEST_F(CollisionTests, TriangleTriangle)
{
    // Test 1: overlap, both orders
    {
        const components::transform other = placed_at({ 0.0f, 1.5f }, { 2.0f, 2.0f });

        expect_exact(contact_of(shape::triangle, unit, shape::triangle, other), { 0.0f, -1.0f }, 0.5f);
        expect_exact(contact_of(shape::triangle, other, shape::triangle, unit), { 0.0f, 1.0f }, 0.5f);
    }

    // Test 2: far apart
    {
        const components::transform other = placed_at({ 0.0f, 10.0f }, { 2.0f, 2.0f });

        EXPECT_FALSE(contact_of(shape::triangle, unit, shape::triangle, other).has_value());
    }
}

TEST_F(CollisionTests, TriangleRectangle)
{
    // Test 1: overlap on the base, both orders
    {
        const components::transform below = placed_at({ 0.0f, -1.5f }, { 2.0f, 2.0f });

        expect_exact(contact_of(shape::triangle, unit, shape::rectangle, below), { 0.0f, 1.0f }, 0.5f);
        expect_exact(contact_of(shape::rectangle, below, shape::triangle, unit), { 0.0f, -1.0f }, 0.5f);
    }

    // Test 2: overlap on a slanted side, both orders
    {
        const glm::vec2 outward = glm::normalize(glm::vec2(2.0f, 1.0f));
        const float depth = 0.2f / std::sqrt(5.0f);

        expect_near(contact_of(shape::triangle, unit, shape::rectangle, side_rectangle), -outward, depth);
        expect_near(contact_of(shape::rectangle, side_rectangle, shape::triangle, unit), outward, depth);
    }

    // Test 3: far apart, both orders
    {
        const components::transform other = placed_at({ 0.0f, -10.0f }, { 2.0f, 2.0f });

        EXPECT_FALSE(contact_of(shape::triangle, unit, shape::rectangle, other).has_value());
        EXPECT_FALSE(contact_of(shape::rectangle, other, shape::triangle, unit).has_value());
    }

    // Test 4: only the slanted side separates them
    {
        const components::transform other = placed_at({ 1.0f, 0.8f });

        EXPECT_FALSE(contact_of(shape::triangle, unit, shape::rectangle, other).has_value());
        EXPECT_FALSE(contact_of(shape::rectangle, other, shape::triangle, unit).has_value());
    }
}

TEST_F(CollisionTests, Touching)
{
    // Test 1: rectangles sharing an edge
    {
        const components::transform other = placed_at({ 2.0f, 0.0f }, { 2.0f, 2.0f });

        expect_exact(contact_of(shape::rectangle, unit, shape::rectangle, other), { -1.0f, 0.0f }, 0.0f);
    }

    // Test 2: a triangle standing on a rectangle
    {
        const components::transform below = placed_at({ 0.0f, -2.0f }, { 2.0f, 2.0f });

        expect_exact(contact_of(shape::triangle, unit, shape::rectangle, below), { 0.0f, 1.0f }, 0.0f);
    }
}

//==============================================================================
//                        Circles
//==============================================================================

TEST_F(CollisionTests, CircleCircle)
{
    // Test 1: overlap, both orders
    {
        const components::transform other = placed_at({ 1.5f, 0.0f }, { 2.0f, 2.0f });

        expect_exact(contact_of(shape::circle, unit, shape::circle, other), { -1.0f, 0.0f }, 0.5f);
        expect_exact(contact_of(shape::circle, other, shape::circle, unit), { 1.0f, 0.0f }, 0.5f);
    }

    // Test 2: touching, both orders
    {
        const components::transform other = placed_at({ 2.0f, 0.0f }, { 2.0f, 2.0f });

        expect_exact(contact_of(shape::circle, unit, shape::circle, other), { -1.0f, 0.0f }, 0.0f);
        expect_exact(contact_of(shape::circle, other, shape::circle, unit), { 1.0f, 0.0f }, 0.0f);
    }

    // Test 3: far apart, both orders
    {
        const components::transform other = placed_at({ 10.0f, 0.0f }, { 2.0f, 2.0f });

        EXPECT_FALSE(contact_of(shape::circle, unit, shape::circle, other).has_value());
        EXPECT_FALSE(contact_of(shape::circle, other, shape::circle, unit).has_value());
    }

    // Test 4: the same center pushes a along +x in both orders
    {
        const components::transform small = placed_at({ 0.0f, 0.0f });

        expect_exact(contact_of(shape::circle, unit, shape::circle, small), { 1.0f, 0.0f }, 1.5f);
        expect_exact(contact_of(shape::circle, small, shape::circle, unit), { 1.0f, 0.0f }, 1.5f);
    }
}

TEST_F(CollisionTests, CircleRectangle)
{
    // Test 1: overlap, both orders
    {
        const components::transform other = placed_at({ 1.5f, 0.0f }, { 2.0f, 2.0f });

        expect_exact(contact_of(shape::circle, unit, shape::rectangle, other), { -1.0f, 0.0f }, 0.5f);
        expect_exact(contact_of(shape::rectangle, other, shape::circle, unit), { 1.0f, 0.0f }, 0.5f);
    }

    // Test 2: touching, both orders
    {
        const components::transform other = placed_at({ 2.0f, 0.0f }, { 2.0f, 2.0f });

        expect_exact(contact_of(shape::circle, unit, shape::rectangle, other), { -1.0f, 0.0f }, 0.0f);
        expect_exact(contact_of(shape::rectangle, other, shape::circle, unit), { 1.0f, 0.0f }, 0.0f);
    }

    // Test 3: far apart, both orders
    {
        const components::transform other = placed_at({ 10.0f, 0.0f }, { 2.0f, 2.0f });

        EXPECT_FALSE(contact_of(shape::circle, unit, shape::rectangle, other).has_value());
        EXPECT_FALSE(contact_of(shape::rectangle, other, shape::circle, unit).has_value());
    }

    // Test 4: circle inside a rectangle, both orders
    {
        const components::transform big = placed_at({ 0.0f, 0.0f }, { 4.0f, 4.0f });
        const components::transform small = placed_at({ 1.0f, 0.0f });

        expect_exact(contact_of(shape::circle, small, shape::rectangle, big), { 1.0f, 0.0f }, 1.5f);
        expect_exact(contact_of(shape::rectangle, big, shape::circle, small), { -1.0f, 0.0f }, 1.5f);
    }

    // Test 5: center exactly on a corner
    {
        const components::transform on_corner = placed_at({ 1.0f, 1.0f });

        expect_exact(contact_of(shape::circle, on_corner, shape::rectangle, unit), { 0.0f, 1.0f }, 0.5f);
    }
}

TEST_F(CollisionTests, CircleTriangle)
{
    // Test 1: overlap on the base, both orders
    {
        const components::transform below = placed_at({ 0.0f, -1.5f }, { 2.0f, 2.0f });

        expect_exact(contact_of(shape::circle, below, shape::triangle, unit), { 0.0f, -1.0f }, 0.5f);
        expect_exact(contact_of(shape::triangle, unit, shape::circle, below), { 0.0f, 1.0f }, 0.5f);
    }

    // Test 2: touching, both orders
    {
        const components::transform below = placed_at({ 0.0f, -2.0f }, { 2.0f, 2.0f });

        expect_exact(contact_of(shape::circle, below, shape::triangle, unit), { 0.0f, -1.0f }, 0.0f);
        expect_exact(contact_of(shape::triangle, unit, shape::circle, below), { 0.0f, 1.0f }, 0.0f);
    }

    // Test 3: far apart, both orders
    {
        const components::transform below = placed_at({ 0.0f, -10.0f }, { 2.0f, 2.0f });

        EXPECT_FALSE(contact_of(shape::circle, below, shape::triangle, unit).has_value());
        EXPECT_FALSE(contact_of(shape::triangle, unit, shape::circle, below).has_value());
    }
}

TEST_F(CollisionTests, CircleNearACorner)
{
    // Test 1: the bounding boxes overlap but the circle doesn't reach a polygon's corner
    {
        for (shape type : { shape::rectangle, shape::triangle })
        {
            const components::transform other = placed_at({ 1.3f, 1.3f });

            EXPECT_FALSE(contact_of(shape::circle, unit, type, other).has_value());
            EXPECT_FALSE(contact_of(type, other, shape::circle, unit).has_value());
        }
    }

    // Test 2: the same for two circles
    {
        const components::transform other = placed_at({ 1.5f, 1.5f }, { 2.0f, 2.0f });

        EXPECT_FALSE(contact_of(shape::circle, unit, shape::circle, other).has_value());
        EXPECT_FALSE(contact_of(shape::circle, other, shape::circle, unit).has_value());
    }
}

TEST_F(CollisionTests, RoundCircleIsNotAPolygon)
{
    // halfway between two of the 16 points, where the polygon is a bit inside the circle
    const float angle = glm::radians(11.25f);
    const glm::vec2 direction(std::cos(angle), std::sin(angle));
    const components::transform other = placed_at(direction * 1.49f);

    // Test 1: a round circle reaches its true radius
    {
        expect_near(contact_of(shape::circle, unit, shape::circle, other), -direction, 0.01f);
    }

    // Test 2: a slightly stretched one is a polygon and falls short
    {
        const components::transform stretched = placed_at({ 0.0f, 0.0f }, { 2.001f, 2.0f });

        EXPECT_FALSE(contact_of(shape::circle, stretched, shape::circle, other).has_value());
    }
}

//==============================================================================
//                        Flip, Stretch, Rotation
//==============================================================================

TEST_F(CollisionTests, Flipped)
{
    // Test 1: a flipped rectangle gives the same result
    {
        const components::transform other = placed_at({ 1.5f, 0.0f }, { 2.0f, 2.0f });

        for (glm::vec2 size : { glm::vec2(-2.0f, 2.0f), glm::vec2(2.0f, -2.0f), glm::vec2(-2.0f, -2.0f) })
        {
            const components::transform flipped = placed_at({ 0.0f, 0.0f }, size);

            expect_exact(contact_of(shape::rectangle, flipped, shape::rectangle, other), { -1.0f, 0.0f }, 0.5f);
        }
    }

    // Test 2: a triangle flipped on x looks the same
    {
        const components::transform flipped = placed_at({ 0.0f, 0.0f }, { -2.0f, 2.0f });

        expect_near(contact_of(shape::triangle, flipped, shape::rectangle, side_rectangle),
                    -glm::normalize(glm::vec2(2.0f, 1.0f)), 0.2f / std::sqrt(5.0f));
    }

    // Test 3: a triangle flipped on y points down
    {
        const components::transform flipped = placed_at({ 0.0f, 0.0f }, { 2.0f, -2.0f });
        const std::optional<collision::contact> upright =
            contact_of(shape::triangle, unit, shape::rectangle, side_rectangle);
        const std::optional<collision::contact> found =
            contact_of(shape::triangle, flipped, shape::rectangle, side_rectangle);

        ASSERT_TRUE(upright.has_value());
        ASSERT_TRUE(found.has_value());
        EXPECT_GT(std::abs(found->depth - upright->depth), 0.1f);
        expect_near(found, glm::normalize(glm::vec2(-2.0f, 1.0f)), 1.2f / std::sqrt(5.0f));
    }
}

TEST_F(CollisionTests, Stretched)
{
    const components::transform wide = placed_at({ 0.0f, 0.0f }, { 4.0f, 2.0f });
    const components::transform other = placed_at({ 2.75f, 0.0f }, { 2.0f, 2.0f });

    expect_exact(contact_of(shape::rectangle, wide, shape::rectangle, other), { -1.0f, 0.0f }, 0.25f);
}

TEST_F(CollisionTests, FlippedAndRotatedCircle)
{
    const components::transform other = placed_at({ 1.5f, 0.0f }, { 2.0f, 2.0f });

    // Test 1: a flipped circle gives the same result
    {
        for (glm::vec2 size : { glm::vec2(-2.0f, 2.0f), glm::vec2(2.0f, -2.0f), glm::vec2(-2.0f, -2.0f) })
        {
            const components::transform flipped = placed_at({ 0.0f, 0.0f }, size);

            expect_exact(contact_of(shape::circle, flipped, shape::circle, other), { -1.0f, 0.0f }, 0.5f);
        }
    }

    // Test 2: a rotated circle gives the same result
    {
        const components::transform rotated = placed_at({ 0.0f, 0.0f }, { 2.0f, 2.0f }, 30.0f);

        expect_near(contact_of(shape::circle, rotated, shape::circle, other), { -1.0f, 0.0f }, 0.5f);
        expect_near(contact_of(shape::circle, rotated, shape::rectangle, other), { -1.0f, 0.0f }, 0.5f);
    }
}

TEST_F(CollisionTests, Tilted)
{
    // Test 1: tilted around x
    {
        for (float degrees : { 30.0f, 45.0f })
        {
            components::transform tilted = rotated_at(glm::vec3(0.0f), degrees, { 1.0f, 0.0f, 0.0f });
            tilted.scale = glm::vec3(2.0f, 2.0f, 1.0f);
            const float edge = std::cos(glm::radians(degrees)) + 0.5f;

            for (shape type : { shape::triangle, shape::rectangle, shape::circle })
            {
                const components::transform inside = placed_at({ 0.0f, edge - 0.05f });
                const components::transform outside = placed_at({ 0.0f, edge + 0.05f });

                expect_near(contact_of(type, tilted, shape::rectangle, inside), { 0.0f, -1.0f }, 0.05f);
                EXPECT_FALSE(contact_of(type, tilted, shape::rectangle, outside).has_value());
            }
        }
    }

    // Test 2: tilted around y
    {
        for (float degrees : { 30.0f, 45.0f })
        {
            components::transform tilted = rotated_at(glm::vec3(0.0f), degrees, { 0.0f, 1.0f, 0.0f });
            tilted.scale = glm::vec3(2.0f, 2.0f, 1.0f);
            const float edge = std::cos(glm::radians(degrees)) + 0.5f;

            for (shape type : { shape::triangle, shape::rectangle, shape::circle })
            {
                // The triangle is only full width at its base
                const float y = type == shape::triangle ? -1.0f : 0.0f;
                const components::transform inside = placed_at({ edge - 0.05f, y });
                const components::transform outside = placed_at({ edge + 0.05f, y });

                expect_near(contact_of(type, tilted, shape::rectangle, inside), { -1.0f, 0.0f }, 0.05f);
                EXPECT_FALSE(contact_of(type, tilted, shape::rectangle, outside).has_value());
            }
        }
    }
}

TEST_F(CollisionTests, StretchedCircle)
{
    const components::transform wide = placed_at({ 0.0f, 0.0f }, { 4.0f, 2.0f });
    const components::transform other = placed_at({ 2.75f, 0.0f }, { 2.0f, 2.0f });

    // Test 1: against a rectangle, both orders
    {
        expect_near(contact_of(shape::circle, wide, shape::rectangle, other), { -1.0f, 0.0f }, 0.25f);
        expect_near(contact_of(shape::rectangle, other, shape::circle, wide), { 1.0f, 0.0f }, 0.25f);
    }

    // Test 2: against a round circle, both orders
    {
        expect_near(contact_of(shape::circle, wide, shape::circle, other), { -1.0f, 0.0f }, 0.25f);
        expect_near(contact_of(shape::circle, other, shape::circle, wide), { 1.0f, 0.0f }, 0.25f);
    }

    // Test 3: sheared by a parent, x and y stay equally long but not at right angles
    {
        const glm::mat4 sheared = placed_at({ 0.0f, 0.0f }, { 2.0f, 1.0f }).local_matrix() *
                                  placed_at({ 0.0f, 0.0f }, { 1.0f, 1.0f }, 45.0f).local_matrix();
        const glm::mat4 rectangle = placed_at({ 1.25f, 0.0f }).local_matrix();

        expect_near(collision::find_contact(shape::circle, sheared, shape::rectangle, rectangle), { -1.0f, 0.0f },
                    0.25f);
    }
}

TEST_F(CollisionTests, Rotated)
{
    const components::transform diamond = placed_at({ 0.0f, 0.0f }, { 2.0f, 2.0f }, 45.0f);

    // Test 1: a diamond's corner inside a rectangle
    {
        const components::transform other = placed_at({ 2.0f, 0.0f }, { 2.0f, 2.0f });

        expect_near(contact_of(shape::rectangle, diamond, shape::rectangle, other), { -1.0f, 0.0f },
                    std::sqrt(2.0f) - 1.0f);
    }

    // Test 2: two rotated rectangles push along a slanted normal
    {
        const glm::vec2 diagonal = glm::normalize(glm::vec2(1.0f, 1.0f));
        const components::transform other = placed_at(diagonal * 1.5f, { 2.0f, 2.0f }, 45.0f);

        expect_near(contact_of(shape::rectangle, diamond, shape::rectangle, other), -diagonal, 0.5f);
    }

    // Test 3: the bounding boxes overlap but the shapes don't
    {
        const components::transform other = placed_at({ 1.3f, 1.3f });

        EXPECT_FALSE(contact_of(shape::rectangle, diamond, shape::rectangle, other).has_value());
    }
}

TEST_F(CollisionTests, OneInsideTheOther)
{
    const components::transform big = placed_at({ 0.0f, 0.0f }, { 4.0f, 4.0f });
    const components::transform small = placed_at({ 1.0f, 0.0f });

    expect_exact(contact_of(shape::rectangle, small, shape::rectangle, big), { 1.0f, 0.0f }, 1.5f);
    expect_exact(contact_of(shape::rectangle, big, shape::rectangle, small), { -1.0f, 0.0f }, 1.5f);
}

//==============================================================================
//                        Far From The Origin
//==============================================================================

TEST_F(CollisionTests, FarFromTheOrigin)
{
    // Test 1: a thin shape keeps its contact
    {
        components::transform thin = placed_at({ 0.0f, 0.0f }, { 1.0f, 0.001f });
        components::transform big = placed_at({ 0.0f, 0.0f }, { 4.0f, 4.0f });
        const std::optional<collision::contact> at_origin = contact_of(shape::rectangle, thin, shape::rectangle, big);
        ASSERT_TRUE(at_origin.has_value());
        EXPECT_NEAR(at_origin->depth, 2.0005f, 1e-5f);

        thin.position.y = 20000.0f;
        big.position.y = 20000.0f;
        expect_exact(contact_of(shape::rectangle, thin, shape::rectangle, big), glm::vec2(at_origin->normal),
                     at_origin->depth);
    }

    // Test 2: distances too big for a float give no contact
    {
        const components::transform other = placed_at({ 1e20f, 0.0f });

        EXPECT_FALSE(contact_of(shape::circle, unit, shape::circle, other).has_value());
        EXPECT_FALSE(contact_of(shape::circle, other, shape::circle, unit).has_value());
    }
}

//==============================================================================
//                        Thickness On Z
//==============================================================================

TEST_F(CollisionTests, ZRange)
{
    components::transform other = placed_at({ 1.5f, 0.0f }, { 2.0f, 2.0f });
    const auto found = [&](const components::transform &a)
    { return contact_of(shape::rectangle, a, shape::rectangle, other); };

    // Test 1: apart
    {
        other.position.z = 2.0f;
        EXPECT_FALSE(found(unit).has_value());

        other.position.z = -2.0f;
        EXPECT_FALSE(found(unit).has_value());
    }

    // Test 2: inside the thickness
    {
        other.position.z = 0.5f;
        expect_exact(found(unit), { -1.0f, 0.0f }, 0.5f);
    }

    // Test 3: exactly at the limit, then just past it
    {
        other.position.z = 1.0f;
        expect_exact(found(unit), { -1.0f, 0.0f }, 0.5f);

        other.position.z = std::nextafter(1.0f, 2.0f);
        EXPECT_FALSE(found(unit).has_value());
    }

    // Test 4: a negative scale.z is as thick as a positive one
    {
        components::transform thick = unit;
        thick.scale.z = -3.0f;

        other.position.z = 2.0f;
        expect_exact(found(thick), { -1.0f, 0.0f }, 0.5f);
    }

    // Test 5: zero thickness still touches at the same z
    {
        components::transform thin = unit;
        thin.scale.z = 0.0f;
        other.scale.z = 0.0f;

        other.position.z = 0.0f;
        expect_exact(found(thin), { -1.0f, 0.0f }, 0.5f);

        other.position.z = 0.001f;
        EXPECT_FALSE(found(thin).has_value());
    }
}

TEST_F(CollisionTests, ThinZOverlap)
{
    components::transform other = placed_at({ 0.25f, 0.0f }, { 2.0f, 2.0f });
    other.position.z = 0.999f;

    expect_exact(contact_of(shape::rectangle, unit, shape::rectangle, other), { -1.0f, 0.0f }, 1.75f);
}

TEST_F(CollisionTests, CircleZRange)
{
    components::transform other = placed_at({ 1.5f, 0.0f }, { 2.0f, 2.0f });

    // Test 1: exactly at the limit
    {
        other.position.z = 1.0f;
        expect_exact(contact_of(shape::circle, unit, shape::circle, other), { -1.0f, 0.0f }, 0.5f);
    }

    // Test 2: just past it
    {
        other.position.z = std::nextafter(1.0f, 2.0f);
        EXPECT_FALSE(contact_of(shape::circle, unit, shape::circle, other).has_value());
    }
}

//==============================================================================
//                        Push Out
//==============================================================================

TEST_F(CollisionTests, PushSeparates)
{
    components::transform raised = placed_at({ 0.25f, 0.0f }, { 2.0f, 2.0f });
    raised.position.z = 0.999f;

    // Test 1: rectangles
    {
        expect_push_separates(shape::rectangle, unit, shape::rectangle, placed_at({ 1.5f, 0.0f }, { 2.0f, 2.0f }));
    }

    // Test 2: triangles
    {
        expect_push_separates(shape::triangle, unit, shape::triangle, placed_at({ 0.3f, 0.7f }, { 2.0f, 2.0f }, 20.0f));
    }

    // Test 3: triangle and rectangle on a slanted side, both orders
    {
        expect_push_separates(shape::triangle, unit, shape::rectangle, side_rectangle);
        expect_push_separates(shape::rectangle, side_rectangle, shape::triangle, unit);
    }

    // Test 4: rotated
    {
        expect_push_separates(shape::rectangle, placed_at({ 0.0f, 0.0f }, { 3.0f, 1.0f }, 30.0f), shape::rectangle,
                              placed_at({ 1.0f, 0.4f }, { 1.0f, 2.0f }, -15.0f));
    }

    // Test 5: one inside the other
    {
        expect_push_separates(shape::rectangle, placed_at({ 1.0f, 0.0f }), shape::rectangle,
                              placed_at({ 0.0f, 0.0f }, { 4.0f, 4.0f }));
    }

    // Test 6: a thin z overlap keeps z
    {
        expect_push_separates(shape::rectangle, unit, shape::rectangle, raised);
    }
}

TEST_F(CollisionTests, CirclePushSeparates)
{
    const components::transform other = placed_at({ 0.8f, 0.9f }, { 1.0f, 1.0f });

    // Test 1: against every 2D shape, both orders
    {
        for (shape type : { shape::circle, shape::rectangle, shape::triangle })
        {
            expect_push_separates(shape::circle, unit, type, other);
            expect_push_separates(type, other, shape::circle, unit);
        }
    }

    // Test 2: stretched and rotated against round
    {
        expect_push_separates(shape::circle, placed_at({ 0.0f, 0.0f }, { 3.0f, 1.0f }, 30.0f), shape::circle, other);
    }

    // Test 3: the same center
    {
        expect_push_separates(shape::circle, unit, shape::circle, unit);
    }
}

//==============================================================================
//                        No Contact
//==============================================================================

TEST_F(CollisionTests, NoContact)
{
    const auto expect_none = [&](shape type, const glm::mat4 &model)
    {
        const glm::mat4 other = unit.local_matrix();

        for (shape other_type : { shape::rectangle, shape::circle })
        {
            EXPECT_FALSE(collision::find_contact(type, model, other_type, other).has_value());
            EXPECT_FALSE(collision::find_contact(other_type, other, type, model).has_value());
        }
    };

    // Test 1: shapes without contacts
    {
        for (shape type : { shape::box, shape::sphere })
            expect_none(type, unit.local_matrix());
    }

    // Test 2: edge-on
    {
        for (glm::vec3 axis : { glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f) })
        {
            for (shape type : { shape::triangle, shape::rectangle, shape::circle })
                expect_none(type, rotated_at(glm::vec3(0.0f), 90.0f, axis).local_matrix());
        }
    }

    // Test 3: zero scale
    {
        for (glm::vec2 size : { glm::vec2(0.0f, 1.0f), glm::vec2(1.0f, 0.0f), glm::vec2(0.0f) })
        {
            for (shape type : { shape::rectangle, shape::circle })
                expect_none(type, placed_at({ 0.0f, 0.0f }, size).local_matrix());
        }
    }

    // Test 4: a parent with zero scale.y leaves the x and y columns of a rotated child parallel
    {
        const glm::mat4 model = placed_at({ 0.0f, 0.0f }, { 1.0f, 0.0f }).local_matrix() *
                                placed_at({ 0.0f, 0.0f }, { 1.0f, 1.0f }, 45.0f).local_matrix();

        expect_none(shape::rectangle, model);
    }

    // Test 5: NaN position
    {
        for (int axis = 0; axis < 3; ++axis)
        {
            components::transform t = unit;
            t.position[axis] = std::numeric_limits<float>::quiet_NaN();

            for (shape type : { shape::rectangle, shape::circle })
                expect_none(type, t.local_matrix());
        }
    }
}

TEST_F(CollisionTests, InvalidShapeIsGuarded)
{
#ifndef NDEBUG
    EXPECT_DEATH((void)contact_of(shape::invalid, unit, shape::rectangle, unit), "invalid shape");
    EXPECT_DEATH((void)contact_of(shape::rectangle, unit, shape::invalid, unit), "invalid shape");
    EXPECT_DEATH((void)contact_of(static_cast<shape>(99), unit, shape::rectangle, unit), "unknown shape");
#else
    EXPECT_FALSE(contact_of(shape::invalid, unit, shape::rectangle, unit).has_value());
    EXPECT_FALSE(contact_of(shape::rectangle, unit, shape::invalid, unit).has_value());
    EXPECT_FALSE(contact_of(static_cast<shape>(99), unit, shape::rectangle, unit).has_value());
#endif
}
