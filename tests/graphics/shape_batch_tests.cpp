#include <gamecoe/component/camera_matrices.hpp>
#include <gamecoe/graphics/buffer.hpp>
#include <gamecoe/graphics/shape_batch.hpp>
#include <gamecoe/utils/colors.hpp>
#include <gamecoe/utils/geometry.hpp>
#include <gamecoe/utils/shape.hpp>
#include <support/gl_context.hpp>
#include <glad/gl.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>
#include <testcoe.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <utility>
#include <vector>

using namespace gamecoe;
using namespace gamecoe::graphics;

namespace
{
    constexpr int TARGET_SIZE = 64;
    constexpr glm::vec3 CAMERA_POSITION{ 100.0f, 50.0f, 10.0f };

    // One world unit is one pixel, and the camera is away from the origin.
    components::camera_matrices pixel_camera()
    {
        constexpr float half = TARGET_SIZE / 2.0f;
        components::camera_matrices camera;
        camera.view = glm::translate(glm::mat4(1.0f), -CAMERA_POSITION);
        camera.projection = glm::ortho(-half, half, -half, half, 0.1f, 100.0f);
        return camera;
    }

    // x and y are in pixels from the bottom left corner, a bigger z is nearer to the camera.
    glm::mat4 at_pixel(float x, float y, float size, float z = 0.0f)
    {
        constexpr float half = TARGET_SIZE / 2.0f;
        const glm::vec3 position{ CAMERA_POSITION.x - half + x, CAMERA_POSITION.y - half + y, z };
        return glm::scale(glm::translate(glm::mat4(1.0f), position), glm::vec3(size));
    }

    color pixel(int x, int y)
    {
        std::array<std::uint8_t, 4> rgba{};
        glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
        return color(rgba[0], rgba[1], rgba[2]);
    }

    float distance_from(float center, int x, int y)
    {
        return std::hypot(static_cast<float>(x) + 0.5f - center, static_cast<float>(y) + 0.5f - center);
    }

    // In pixels, positive inside the triangle and negative outside.
    float triangle_depth(float center, float size, int x, int y)
    {
        const std::array<glm::vec3, 3> corners = geometry::triangle::vertices();
        const glm::vec2 point = glm::vec2(x, y) + 0.5f - center;
        float depth = std::numeric_limits<float>::max();
        for (std::size_t i = 0; i < corners.size(); ++i)
        {
            const glm::vec2 from = glm::vec2(corners[i]) * size;
            const glm::vec2 side = glm::normalize(glm::vec2(corners[(i + 1) % 3]) * size - from);
            const glm::vec2 offset = point - from;
            depth = std::min(depth, side.x * offset.y - side.y * offset.x);
        }
        return depth;
    }

    void clear_target()
    {
        glDepthMask(GL_TRUE);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    }
} // namespace

//==============================================================================
//              ShapeBatchTests - graphics::shape_batch class tests
//==============================================================================

TESTCOE_DESCRIBE_SUITE(ShapeBatchTests, "Instanced shape drawing tests");
class ShapeBatchTests : public GLContextTest
{
protected:
    std::uint32_t m_framebuffer = 0;
    std::array<std::uint32_t, 2> m_renderbuffers{};
    std::optional<shape_batch> m_batch;

    void SetUp() override
    {
        SKIP_IF_NO_GL();

        glGenFramebuffers(1, &m_framebuffer);
        glBindFramebuffer(GL_FRAMEBUFFER, m_framebuffer);
        glGenRenderbuffers(2, m_renderbuffers.data());
        glBindRenderbuffer(GL_RENDERBUFFER, m_renderbuffers[0]);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, TARGET_SIZE, TARGET_SIZE);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, m_renderbuffers[0]);
        glBindRenderbuffer(GL_RENDERBUFFER, m_renderbuffers[1]);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, TARGET_SIZE, TARGET_SIZE);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, m_renderbuffers[1]);
        ASSERT_EQ(glCheckFramebufferStatus(GL_FRAMEBUFFER), static_cast<GLenum>(GL_FRAMEBUFFER_COMPLETE));

        glViewport(0, 0, TARGET_SIZE, TARGET_SIZE);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        clear_target();

        auto result = shape_batch::create();
        ASSERT_TRUE(result.has_value());
        m_batch.emplace(std::move(*result));
    }

    void TearDown() override
    {
        m_batch.reset();
        if (m_framebuffer == 0) return;

        glDeleteFramebuffers(1, &m_framebuffer);
        glDeleteRenderbuffers(2, m_renderbuffers.data());
    }

    void draw(std::span<const shape_instance> instances)
    {
        EXPECT_TRUE(m_batch->draw(instances, pixel_camera()).has_value());
    }
};

//==============================================================================
//                        Drawing
//==============================================================================

TEST_F(ShapeBatchTests, Shapes2D)
{
    // Test 1: triangle, rectangle and circle from one list
    {
        draw(std::vector<shape_instance>{ { at_pixel(16, 48, 20), colors::orange(), shape::triangle },
                                          { at_pixel(48, 48, 20), colors::royal_blue(), shape::rectangle },
                                          { at_pixel(32, 16, 20), colors::crimson(), shape::circle } });

        EXPECT_EQ(pixel(16, 48), colors::orange());
        EXPECT_EQ(pixel(8, 39), colors::orange());
        EXPECT_EQ(pixel(8, 56), colors::black());

        EXPECT_EQ(pixel(48, 48), colors::royal_blue());
        EXPECT_EQ(pixel(39, 39), colors::royal_blue());
        EXPECT_EQ(pixel(56, 56), colors::royal_blue());

        EXPECT_EQ(pixel(32, 16), colors::crimson());
        EXPECT_EQ(pixel(23, 7), colors::black());
        EXPECT_EQ(pixel(40, 24), colors::black());
    }

    // Test 2: rotation and uneven scale
    {
        clear_target();
        const glm::mat4 rotated = glm::rotate(at_pixel(32, 32, 1), glm::radians(45.0f), glm::vec3(0.0f, 0.0f, 1.0f));
        draw(std::vector<shape_instance>{
            { glm::scale(rotated, glm::vec3(40.0f, 6.0f, 1.0f)), colors::lime(), shape::rectangle } });

        EXPECT_EQ(pixel(42, 42), colors::lime());
        EXPECT_EQ(pixel(21, 21), colors::lime());
        EXPECT_EQ(pixel(42, 21), colors::black());
        EXPECT_EQ(pixel(21, 42), colors::black());
    }

    // Test 3: color alpha blends with what is behind
    {
        clear_target();
        draw(std::vector<shape_instance>{ { at_pixel(32, 32, 20), color(255, 0, 255, 128), shape::rectangle } });

        EXPECT_NEAR(pixel(32, 32).red(), 128, 1);
        EXPECT_EQ(pixel(32, 32).green(), 0);
        EXPECT_NEAR(pixel(32, 32).blue(), 128, 1);
    }

    // Test 4: a shorter list after a longer one draws only its own shapes
    {
        clear_target();
        draw(std::vector<shape_instance>{ { at_pixel(16, 16, 20), colors::red(), shape::rectangle },
                                          { at_pixel(48, 48, 20), colors::red(), shape::triangle },
                                          { at_pixel(16, 48, 20), colors::red(), shape::circle } });
        clear_target();
        draw(std::vector<shape_instance>{ { at_pixel(48, 16, 20), colors::cyan(), shape::circle } });

        EXPECT_EQ(pixel(48, 16), colors::cyan());
        EXPECT_EQ(pixel(16, 16), colors::black());
        EXPECT_EQ(pixel(48, 48), colors::black());
        EXPECT_EQ(pixel(16, 48), colors::black());
    }

    // Test 5: a triangle covers the same pixels as geometry::triangle
    {
        constexpr float center = TARGET_SIZE / 2.0f;
        clear_target();
        draw(std::vector<shape_instance>{ { at_pixel(center, center, 47), colors::lime(), shape::triangle } });

        for (int y = 0; y < TARGET_SIZE; ++y)
        {
            for (int x = 0; x < TARGET_SIZE; ++x)
            {
                const float depth = triangle_depth(center, 47, x, y);
                if (std::abs(depth) < 0.01f) continue;
                EXPECT_EQ(pixel(x, y), depth > 0.0f ? colors::lime() : colors::black()) << x << ", " << y;
            }
        }
    }
}

TEST_F(ShapeBatchTests, SkippedInstances)
{
    // Test 1: alpha 0 leaves no depth behind, so it can't hide a later shape
    {
        draw(std::vector<shape_instance>{ { at_pixel(32, 32, 20, 1.0f), color(255, 0, 0, 0), shape::rectangle },
                                          { at_pixel(32, 32, 20), colors::lime(), shape::rectangle } });
        EXPECT_EQ(pixel(32, 32), colors::lime());
    }

    // Test 2: a list with nothing to draw makes no GL call
    {
        clear_target();
        auto other = buffer::create_uniform_buffer(components::CAMERA_UBO_BINDING_POINT);
        ASSERT_TRUE(other.has_value());
        glUseProgram(0);

        draw({});
        draw(std::vector<shape_instance>{ { at_pixel(32, 32, 20), color(255, 0, 0, 0), shape::circle } });

        GLint program = -1;
        glGetIntegerv(GL_CURRENT_PROGRAM, &program);
        EXPECT_EQ(program, 0);
        GLint camera_buffer = -1;
        glGetIntegeri_v(GL_UNIFORM_BUFFER_BINDING, components::CAMERA_UBO_BINDING_POINT, &camera_buffer);
        EXPECT_EQ(static_cast<std::uint32_t>(camera_buffer), other->id());
    }
}

TEST_F(ShapeBatchTests, InvalidShape)
{
    const std::vector<shape_instance> instances{ { at_pixel(32, 32, 20), colors::red(), shape::invalid } };
#ifndef NDEBUG
    EXPECT_DEATH((void)m_batch->draw(instances, pixel_camera()), "invalid shape");
#else
    draw(instances);
    EXPECT_EQ(pixel(32, 32), colors::black());
#endif
}

//==============================================================================
//                        Circle Edges
//==============================================================================

TEST_F(ShapeBatchTests, CircleEdges)
{
    constexpr float center = TARGET_SIZE / 2.0f;

    // Test 1: the soft edge is inside the radius
    {
        draw(std::vector<shape_instance>{ { at_pixel(center, center, 40), colors::white(), shape::circle } });

        int soft_pixels = 0;
        for (int y = 0; y < TARGET_SIZE; ++y)
        {
            for (int x = 0; x < TARGET_SIZE; ++x)
            {
                const float distance = distance_from(center, x, y);
                const int red = pixel(x, y).red();
                if (distance >= 20.0f)
                {
                    EXPECT_EQ(red, 0) << x << ", " << y;
                }
                if (distance <= 18.0f)
                {
                    EXPECT_EQ(red, 255) << x << ", " << y;
                }
                if (red > 0 && red < 255) ++soft_pixels;
            }
        }
        EXPECT_GT(soft_pixels, 0);
    }

    // Test 2: the corners don't hide a later shape behind them
    {
        clear_target();
        draw(std::vector<shape_instance>{ { at_pixel(center, center, 40, 1.0f), colors::red(), shape::circle },
                                          { at_pixel(center, center, 60), colors::lime(), shape::rectangle } });

        EXPECT_EQ(pixel(32, 32), colors::red());
        for (int x : { 13, 50 })
            for (int y : { 13, 50 })
                EXPECT_EQ(pixel(x, y), colors::lime()) << x << ", " << y;
    }

    // Test 3: a circle on a circle of the same color has no dark ring
    {
        clear_target();
        draw(std::vector<shape_instance>{ { at_pixel(center, center, 56), colors::white(), shape::circle },
                                          { at_pixel(center, center, 30, 1.0f), colors::white(), shape::circle } });

        for (int y = 0; y < TARGET_SIZE; ++y)
        {
            for (int x = 0; x < TARGET_SIZE; ++x)
            {
                if (distance_from(center, x, y) > 25.0f) continue;
                EXPECT_EQ(pixel(x, y), colors::white()) << x << ", " << y;
            }
        }
    }
}

//==============================================================================
//                        List Order
//==============================================================================

TEST_F(ShapeBatchTests, ListOrder)
{
    // Test 1: shapes at the same depth keep list order, whatever their kind
    {
        draw(std::vector<shape_instance>{ { at_pixel(32, 32, 60), colors::red(), shape::rectangle },
                                          { at_pixel(32, 32, 50), colors::lime(), shape::triangle },
                                          { at_pixel(32, 32, 20), colors::blue(), shape::rectangle },
                                          { at_pixel(32, 32, 12), colors::yellow(), shape::triangle },
                                          { at_pixel(32, 32, 6), colors::cyan(), shape::circle } });

        EXPECT_EQ(pixel(4, 60), colors::red());
        EXPECT_EQ(pixel(12, 9), colors::lime());
        EXPECT_EQ(pixel(32, 24), colors::blue());
        EXPECT_EQ(pixel(28, 26), colors::yellow());
        EXPECT_EQ(pixel(32, 31), colors::cyan());
    }

    // Test 2: with depth writes off a later shape covers a nearer one
    {
        clear_target();
        glDepthMask(GL_FALSE);
        draw(std::vector<shape_instance>{ { at_pixel(32, 32, 40, 2.0f), colors::red(), shape::rectangle },
                                          { at_pixel(32, 32, 40, 1.0f), colors::lime(), shape::triangle },
                                          { at_pixel(32, 32, 10), colors::blue(), shape::rectangle } });

        EXPECT_EQ(pixel(14, 50), colors::red());
        EXPECT_EQ(pixel(18, 14), colors::lime());
        EXPECT_EQ(pixel(32, 32), colors::blue());
    }
}

//==============================================================================
//                        Camera
//==============================================================================

TEST_F(ShapeBatchTests, CameraSurvivesOtherUniformBuffer)
{
    const std::vector<shape_instance> instances{ { at_pixel(48, 16, 20), colors::red(), shape::rectangle } };
    draw(instances);
    clear_target();

    auto other = buffer::create_uniform_buffer(components::CAMERA_UBO_BINDING_POINT);
    ASSERT_TRUE(other.has_value());
    const std::array<glm::mat4, 3> zeros{};
    ASSERT_TRUE(other->upload_data(zeros.data(), sizeof(zeros)).has_value());

    draw(instances);
    EXPECT_EQ(pixel(48, 16), colors::red());
    EXPECT_EQ(pixel(16, 48), colors::black());
}

//==============================================================================
//                        Older Errors
//==============================================================================

TEST_F(ShapeBatchTests, OlderErrorIgnored)
{
    // Test 1: create
    glEnable(GL_NONE);
    EXPECT_TRUE(shape_batch::create().has_value());

    // Test 2: draw
    glEnable(GL_NONE);
    draw(std::vector<shape_instance>{ { at_pixel(32, 32, 20), colors::red(), shape::rectangle } });
}

//==============================================================================
//                        Move Construction
//==============================================================================

TEST_F(ShapeBatchTests, MoveConstruction)
{
    shape_batch moved(std::move(*m_batch));
    m_batch.reset();

    const std::vector<shape_instance> instances{ { at_pixel(32, 32, 20), colors::red(), shape::circle } };
    ASSERT_TRUE(moved.draw(instances, pixel_camera()).has_value());
    EXPECT_EQ(pixel(32, 32), colors::red());
}
