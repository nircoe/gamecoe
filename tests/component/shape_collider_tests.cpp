#include <gamecoe/component/shape_collider.hpp>
#include <gtest/gtest.h>
#include <testcoe.hpp>

using namespace gamecoe;

//==============================================================================
//              ShapeColliderTests - shape_collider component tests
//==============================================================================

TESTCOE_DESCRIBE_SUITE(ShapeColliderTests, "Shape collider component tests");
class ShapeColliderTests : public ::testing::Test
{
};

//==============================================================================
//                        Shapes
//==============================================================================

TEST_F(ShapeColliderTests, DefaultAndFactories)
{
    EXPECT_EQ(components::shape_collider{}.kind, shape::invalid);
    EXPECT_EQ(components::shape_collider::triangle().kind, shape::triangle);
    EXPECT_EQ(components::shape_collider::rectangle().kind, shape::rectangle);
    EXPECT_EQ(components::shape_collider::box().kind, shape::box);
    EXPECT_EQ(components::shape_collider::circle().kind, shape::circle);
    EXPECT_EQ(components::shape_collider::sphere().kind, shape::sphere);
}
