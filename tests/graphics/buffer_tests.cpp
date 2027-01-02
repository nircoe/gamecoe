#include <gamecoe/graphics/buffer.hpp>
#include <support/gl_context.hpp>
#include <glad/gl.h>
#include <gtest/gtest.h>
#include <testcoe.hpp>
#include <cstddef>
#include <cstdint>
#include <utility>

using namespace gamecoe;
using namespace gamecoe::graphics;

//==============================================================================
//              GraphicsBufferTests - graphics::buffer class tests
//==============================================================================

TESTCOE_DESCRIBE_SUITE(GraphicsBufferTests, "Graphics buffer class tests");
class GraphicsBufferTests : public GLContextTest
{
};

//==============================================================================
//                        Creation
//==============================================================================

TEST_F(GraphicsBufferTests, Creation)
{
    SKIP_IF_NO_GL();

    // Test 1: create vertex buffer
    {
        auto result = buffer::create_vertex_buffer();
        ASSERT_TRUE(result.has_value());

        EXPECT_NE(result->id(), 0u);
        EXPECT_EQ(result->target(), static_cast<std::uint32_t>(GL_ARRAY_BUFFER));
    }

    // Test 2: create index buffer
    {
        auto result = buffer::create_index_buffer();
        ASSERT_TRUE(result.has_value());

        EXPECT_NE(result->id(), 0u);
        EXPECT_EQ(result->target(), static_cast<std::uint32_t>(GL_ELEMENT_ARRAY_BUFFER));
    }

    // Test 3: create uniform buffer
    {
        auto result = buffer::create_uniform_buffer(0);
        ASSERT_TRUE(result.has_value());

        EXPECT_NE(result->id(), 0u);
        EXPECT_EQ(result->target(), static_cast<std::uint32_t>(GL_UNIFORM_BUFFER));
    }
}

//==============================================================================
//                        Data Upload
//==============================================================================

TEST_F(GraphicsBufferTests, UploadData)
{
    SKIP_IF_NO_GL();

    auto result = buffer::create_vertex_buffer();
    ASSERT_TRUE(result.has_value());

    float data[] = { 0.0f, 1.0f, 2.0f, 3.0f };

    // Test 1: first upload allocates storage
    auto first = result->upload_data(data, sizeof(data));
    EXPECT_TRUE(first.has_value());

    // Test 2: second upload reuses the already-allocated storage
    auto second = result->upload_data(data, sizeof(data));
    EXPECT_TRUE(second.has_value());

    const auto storage_size = [&result]
    {
        GLint size = 0;
        glBindBuffer(GL_ARRAY_BUFFER, result->id());
        glGetBufferParameteriv(GL_ARRAY_BUFFER, GL_BUFFER_SIZE, &size);
        return static_cast<std::size_t>(size);
    };
    const float more_data[16] = {};

    // Test 3: a slightly bigger upload doubles the storage
    EXPECT_TRUE(result->upload_data(more_data, 5 * sizeof(float)).has_value());
    EXPECT_EQ(storage_size(), 2 * sizeof(data));

    // Test 4: an upload that fits keeps the storage
    EXPECT_TRUE(result->upload_data(more_data, 8 * sizeof(float)).has_value());
    EXPECT_EQ(storage_size(), 2 * sizeof(data));

    // Test 5: an upload bigger than double gets exactly its size
    EXPECT_TRUE(result->upload_data(more_data, sizeof(more_data)).has_value());
    EXPECT_EQ(storage_size(), sizeof(more_data));
}

//==============================================================================
//                        Older Errors
//==============================================================================

TEST_F(GraphicsBufferTests, OlderErrorIgnored)
{
    SKIP_IF_NO_GL();

    // Test 1: create a uniform buffer
    glEnable(GL_NONE);
    auto uniform = buffer::create_uniform_buffer(0);
    ASSERT_TRUE(uniform.has_value());

    const float data[] = { 0.0f, 1.0f, 2.0f, 3.0f };

    // Test 2: upload that grows the storage
    glEnable(GL_NONE);
    EXPECT_TRUE(uniform->upload_data(data, sizeof(data)).has_value());

    // Test 3: upload into the same storage
    glEnable(GL_NONE);
    EXPECT_TRUE(uniform->upload_data(data, sizeof(data)).has_value());
}

//==============================================================================
//                        Move Construction
//==============================================================================

TEST_F(GraphicsBufferTests, MoveConstruction)
{
    SKIP_IF_NO_GL();

    auto result = buffer::create_vertex_buffer();
    ASSERT_TRUE(result.has_value());

    std::uint32_t original_id = result->id();

    buffer moved(std::move(*result));

    EXPECT_EQ(moved.id(), original_id);
    EXPECT_EQ(moved.target(), static_cast<std::uint32_t>(GL_ARRAY_BUFFER));
}

//==============================================================================
//                        Move Assignment (double-destroy regression guard)
//==============================================================================

TEST_F(GraphicsBufferTests, MoveAssignmentNoDoubleDestroy)
{
    SKIP_IF_NO_GL();

    auto result1 = buffer::create_vertex_buffer();
    ASSERT_TRUE(result1.has_value());

    auto result2 = buffer::create_index_buffer();
    ASSERT_TRUE(result2.has_value());

    buffer b1(std::move(*result1));
    buffer b2(std::move(*result2));

    b1 = std::move(b2);

    // Different targets so this proves state actually transferred, not just that nothing
    // crashed. The still-implicit part: a clean return here lets both destructors run at
    // scope exit without a double glDeleteBuffers() on the same GL buffer id.
    EXPECT_EQ(b1.target(), static_cast<std::uint32_t>(GL_ELEMENT_ARRAY_BUFFER));
}
