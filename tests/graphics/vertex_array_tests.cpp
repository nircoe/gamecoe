#include <gamecoe/graphics/vertex_array.hpp>
#include <gamecoe/utils/error.hpp>
#include <support/gl_context.hpp>
#include <gtest/gtest.h>
#include <testcoe.hpp>
#include <cstddef>
#include <cstdint>
#include <utility>

using namespace gamecoe;
using namespace gamecoe::graphics;

//==============================================================================
//              VertexArrayTests - graphics::vertex_array class tests
//==============================================================================

TESTCOE_DESCRIBE_SUITE(VertexArrayTests, "Vertex array class tests");
class VertexArrayTests : public GLContextTest
{
protected:
    static void TearDownTestSuite()
    {
        vertex_array::destroy_shape_vertex_arrays();
        GLContextTest::TearDownTestSuite();
    }
};

//==============================================================================
//                        Creation
//==============================================================================

TEST_F(VertexArrayTests, Creation)
{
    SKIP_IF_NO_GL();

    // Test 1: create without indices
    {
        float vertices[] = { 0.0f, 0.5f, 0.0f, -0.5f, -0.5f, 0.0f, 0.5f, -0.5f, 0.0f };
        std::size_t vertex_count = 3;

        auto result = vertex_array::create(vertices, 3);
        ASSERT_TRUE(result.has_value());

        EXPECT_FALSE(result->has_indices());
        EXPECT_EQ(result->vertex_count(), vertex_count);
    }

    // Test 2: create with indices
    {
        float vertices[] = { -0.5f, -0.5f, 0.0f, 0.5f, -0.5f, 0.0f, 0.5f, 0.5f, 0.0f, -0.5f, 0.5f, 0.0f };
        std::uint32_t indices[] = { 0, 1, 2, 2, 3, 0 };
        std::size_t vertex_count = 4;
        std::size_t index_count = 6;

        auto result = vertex_array::create(vertices, 3, indices);
        ASSERT_TRUE(result.has_value());

        EXPECT_TRUE(result->has_indices());
        EXPECT_EQ(result->vertex_count(), vertex_count);
        EXPECT_EQ(result->index_count(), index_count);
    }

    // Test 3: vertex_size above 3 sets the vertex count
    {
        float vertices[] = { 0.0f, 0.5f, 0.0f, 1.0f, 1.0f, -0.5f, -0.5f, 0.0f, 0.0f, 0.0f };

        auto result = vertex_array::create(vertices, 5);
        ASSERT_TRUE(result.has_value());

        EXPECT_EQ(result->vertex_count(), 2u);
    }

    // Test 4: vertex_size below 3 fails
    {
        float vertices[] = { 0.0f, 0.5f, 0.0f, -0.5f, -0.5f, 0.0f };

        for (std::size_t vertex_size : { std::size_t{ 0 }, std::size_t{ 2 } })
        {
            auto result = vertex_array::create(vertices, vertex_size);
            ASSERT_FALSE(result.has_value());
            EXPECT_EQ(result.error().code, error_code::invalid_argument);
        }
    }

    // Test 5: vertices size not divisible by vertex_size fails
    {
        float vertices[] = { 0.0f, 0.5f, 0.0f, -0.5f };

        auto result = vertex_array::create(vertices, 3);
        ASSERT_FALSE(result.has_value());
        EXPECT_EQ(result.error().code, error_code::invalid_argument);
    }
}

//==============================================================================
//                        Move Construction
//==============================================================================

TEST_F(VertexArrayTests, MoveConstruction)
{
    SKIP_IF_NO_GL();

    float vertices[] = { 0.0f, 0.5f, 0.0f, -0.5f, -0.5f, 0.0f, 0.5f, -0.5f, 0.0f };
    std::size_t vertex_count = 3;

    auto result = vertex_array::create(vertices, 3);
    ASSERT_TRUE(result.has_value());

    vertex_array moved(std::move(*result));

    EXPECT_FALSE(moved.has_indices());
    EXPECT_EQ(moved.vertex_count(), vertex_count);
}

//==============================================================================
//                        Move Assignment (double-destroy regression guard)
//==============================================================================

TEST_F(VertexArrayTests, MoveAssignmentNoDoubleDestroy)
{
    SKIP_IF_NO_GL();

    float vertices1[] = { 0.0f, 0.5f, 0.0f, -0.5f, -0.5f, 0.0f, 0.5f, -0.5f, 0.0f };

    float vertices2[] = { -0.5f, -0.5f, 0.0f, 0.5f, -0.5f, 0.0f, 0.5f, 0.5f, 0.0f, -0.5f, 0.5f, 0.0f };
    std::uint32_t indices2[] = { 0, 1, 2, 2, 3, 0 };
    std::size_t vertex_count2 = 4;
    std::size_t index_count2 = 6;

    auto result1 = vertex_array::create(vertices1, 3);
    ASSERT_TRUE(result1.has_value());

    auto result2 = vertex_array::create(vertices2, 3, indices2);
    ASSERT_TRUE(result2.has_value());

    vertex_array va1(std::move(*result1));
    vertex_array va2(std::move(*result2));

    va1 = std::move(va2);

    // Different vertex/index counts so this proves state actually transferred, not just that
    // nothing crashed. The still-implicit part: a clean return here lets both destructors run
    // at scope exit without a double glDeleteVertexArrays() on the same GL vertex array id.
    EXPECT_TRUE(va1.has_indices());
    EXPECT_EQ(va1.vertex_count(), vertex_count2);
    EXPECT_EQ(va1.index_count(), index_count2);
}

//==============================================================================
//                        Shape Cache
//==============================================================================

TEST_F(VertexArrayTests, ShapeCache)
{
    SKIP_IF_NO_GL();

    // Test 1: shape cache returns valid instances
    {
        const vertex_array *triangle_va = vertex_array::triangle();
        const vertex_array *rectangle_va = vertex_array::rectangle();
        const vertex_array *box_va = vertex_array::box();

        EXPECT_NE(triangle_va, nullptr);
        EXPECT_NE(rectangle_va, nullptr);
        EXPECT_NE(box_va, nullptr);
    }

    // Test 2: shape cache returns the same pointer
    {
        const vertex_array *first = vertex_array::triangle();
        const vertex_array *second = vertex_array::triangle();

        EXPECT_EQ(first, second);
    }

    // Test 3: destroy_shape_vertex_arrays() rebuilds a fresh instance
    {
        const vertex_array *before = vertex_array::triangle();
        ASSERT_NE(before, nullptr);

        // Regression guard: destroy_shape_vertex_arrays() must null the shape cache pointers, so
        // triangle() rebuilds instead of returning freed memory.
        vertex_array::destroy_shape_vertex_arrays();

        const vertex_array *after = vertex_array::triangle();
        ASSERT_NE(after, nullptr);
        EXPECT_GT(after->vertex_count(), 0u);
    }
}
