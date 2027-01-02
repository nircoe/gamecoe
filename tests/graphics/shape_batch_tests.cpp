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

    components::camera_matrices perspective_camera()
    {
        components::camera_matrices camera;
        camera.view = glm::translate(glm::mat4(1.0f), -CAMERA_POSITION);
        camera.projection = glm::perspective(glm::radians(90.0f), 1.0f, 0.1f, 100.0f);
        return camera;
    }

    glm::mat4 in_front_of_camera(float distance, const glm::vec3 &scale)
    {
        const glm::vec3 position = CAMERA_POSITION - glm::vec3(0.0f, 0.0f, distance);
        return glm::scale(glm::translate(glm::mat4(1.0f), position), scale);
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

    void draw(std::span<const shape_instance> instances, const components::camera_matrices &camera = pixel_camera())
    {
        EXPECT_TRUE(m_batch->draw(instances, camera).has_value());
    }

    void expect_blended_once(shape kind, const glm::mat4 &model, const components::camera_matrices &camera)
    {
        clear_target();
        draw(std::vector<shape_instance>{ { model, colors::white(), kind } }, camera);
        std::vector<int> opaque;
        for (int y = 0; y < TARGET_SIZE; ++y)
            for (int x = 0; x < TARGET_SIZE; ++x)
                opaque.push_back(pixel(x, y).red());
        EXPECT_GT(pixel(32, 32).red(), 0);

        for (GLboolean depth_writes : { GL_FALSE, GL_TRUE })
        {
            clear_target();
            glDepthMask(depth_writes);
            draw(std::vector<shape_instance>{ { model, color(255, 255, 255, 128), kind } }, camera);
            for (int y = 0; y < TARGET_SIZE; ++y)
                for (int x = 0; x < TARGET_SIZE; ++x)
                    EXPECT_NEAR(pixel(x, y).red(), opaque[y * TARGET_SIZE + x] * 128 / 255, 1) << x << ", " << y;
        }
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

TEST_F(ShapeBatchTests, AllShapes)
{
    const glm::mat4 turned =
        glm::rotate(at_pixel(48, 48, 16, -30.0f), glm::radians(45.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    draw(std::vector<shape_instance>{ { at_pixel(12, 12, 16), colors::orange(), shape::triangle },
                                      { at_pixel(16.5f, 48.5f, 20, -30.0f), colors::red(), shape::sphere },
                                      { at_pixel(32, 12, 16), colors::royal_blue(), shape::rectangle },
                                      { turned, colors::lime(), shape::box },
                                      { at_pixel(52, 12, 16), colors::crimson(), shape::circle } });

    EXPECT_EQ(pixel(12, 12), colors::orange());
    EXPECT_EQ(pixel(5, 18), colors::black());

    EXPECT_NEAR(pixel(16, 48).red(), 204, 3);
    EXPECT_EQ(pixel(7, 39), colors::black());
    EXPECT_EQ(pixel(24, 56), colors::black());

    EXPECT_EQ(pixel(32, 12), colors::royal_blue());
    EXPECT_EQ(pixel(25, 5), colors::royal_blue());

    // The turned box is 16 * sqrt(2) wide
    EXPECT_EQ(pixel(48, 48), colors::lime());
    EXPECT_EQ(pixel(37, 41), colors::lime());
    EXPECT_EQ(pixel(58, 55), colors::lime());
    EXPECT_EQ(pixel(35, 48), colors::black());
    EXPECT_EQ(pixel(48, 57), colors::black());

    EXPECT_EQ(pixel(52, 12), colors::crimson());
    EXPECT_EQ(pixel(45, 5), colors::black());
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

    // Test 3: a sphere with a zero scale axis draws nothing and leaves no depth behind, also under a rotated parent
    {
        const glm::vec3 axis = glm::normalize(glm::vec3(1.0f, 2.0f, 3.0f));
        const glm::mat4 zero_scale = glm::scale(at_pixel(32, 32, 20), glm::vec3(1.0f, 1.0f, 0.0f));
        const glm::mat4 rotated_child = glm::rotate(zero_scale, 0.7f, axis);
        const glm::mat4 rotated_parent =
            glm::scale(glm::rotate(at_pixel(32, 32, 20), 0.7f, axis), { 1.0f, 1.0f, 0.0f });
        for (const glm::mat4 &model : { zero_scale, rotated_child, glm::rotate(rotated_parent, 0.9f, axis) })
        {
            clear_target();
            draw(std::vector<shape_instance>{ { model, colors::red(), shape::sphere },
                                              { at_pixel(32, 32, 60, -30.0f), colors::lime(), shape::rectangle } });
            for (int y = 10; y < 54; ++y)
                for (int x = 10; x < 54; ++x)
                    EXPECT_EQ(pixel(x, y), colors::lime()) << x << ", " << y;
        }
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
//                        Spheres
//==============================================================================

TEST_F(ShapeBatchTests, SphereSurface)
{
    constexpr float center = TARGET_SIZE / 2.0f;
    const auto expect_disc = [](float radius)
    {
        for (int y = 0; y < TARGET_SIZE; ++y)
        {
            for (int x = 0; x < TARGET_SIZE; ++x)
            {
                const float distance = distance_from(center, x, y);
                if (std::abs(distance - radius) < 0.05f) continue;
                EXPECT_EQ(pixel(x, y).red() > 0, distance < radius) << x << ", " << y;
            }
        }
    };

    // Test 1: an orthographic sphere is a clean disc
    {
        draw(std::vector<shape_instance>{ { at_pixel(center, center, 40, -30.0f), colors::white(), shape::sphere } });
        expect_disc(20.0f);
    }

    // Test 2: a shape that cuts through the sphere leaves only the cap in front of it, 12 in front of the center
    {
        draw(std::vector<shape_instance>{ { at_pixel(center, center, 60, -18.0f), colors::blue(), shape::rectangle } });
        expect_disc(16.0f);
    }

    // Test 3: a perspective sphere, radius 1 and 2 away is 30 degrees from the center to the edge
    {
        clear_target();
        draw(std::vector<shape_instance>{ { in_front_of_camera(2.0f, glm::vec3(2.0f)), colors::white(),
                                            shape::sphere } },
             perspective_camera());
        expect_disc(center * std::tan(glm::radians(30.0f)));
    }
}

TEST_F(ShapeBatchTests, SphereBlendedOnce)
{
    // Test 1: orthographic, turned so more than one side of the mesh faces the camera
    for (const glm::vec3 &scale : { glm::vec3(1.0f), glm::vec3(-1.0f), glm::vec3(-1.0f, 1.0f, 1.0f) })
    {
        const glm::mat4 turned =
            glm::rotate(at_pixel(32, 32, 30, -30.0f), 0.7f, glm::normalize(glm::vec3(1.0f, 2.0f, 3.0f)));
        expect_blended_once(shape::sphere, glm::scale(turned, scale), pixel_camera());
    }

    // Test 2: perspective
    for (float size : { 2.0f, -2.0f })
        expect_blended_once(shape::sphere, in_front_of_camera(2.0f, glm::vec3(size)), perspective_camera());
}

TEST_F(ShapeBatchTests, SphereOnNearPlane)
{
    constexpr float center = TARGET_SIZE / 2.0f;
    constexpr float near_plane = CAMERA_POSITION.z - 0.1f;

    // Test 1: a sphere cut 12 in front of its center shows its inside there, behind a shape at the center
    for (float size : { 40.0f, -40.0f })
    {
        clear_target();
        const float z = near_plane - 12.0f;
        draw(std::vector<shape_instance>{ { at_pixel(center, center, size, z), colors::white(), shape::sphere },
                                          { at_pixel(center, center, 60, z), colors::blue(), shape::rectangle } });
        for (int y = 0; y < TARGET_SIZE; ++y)
        {
            for (int x = 0; x < TARGET_SIZE; ++x)
            {
                const float distance = distance_from(center, x, y);
                if (distance > 29.0f || std::abs(distance - 16.0f) < 0.05f || std::abs(distance - 20.0f) < 0.05f)
                    continue;
                const bool is_sphere = distance > 16.0f && distance < 20.0f;
                EXPECT_EQ(pixel(x, y).red() > 0, is_sphere) << x << ", " << y;
                if (!is_sphere)
                {
                    EXPECT_EQ(pixel(x, y), colors::blue()) << x << ", " << y;
                }
            }
        }
    }

    // Test 2: cut 16 behind its center, only the back of the sphere is left
    {
        clear_target();
        draw(std::vector<shape_instance>{
            { at_pixel(center, center, 40, near_plane + 16.0f), colors::white(), shape::sphere } });
        for (int y = 0; y < TARGET_SIZE; ++y)
        {
            for (int x = 0; x < TARGET_SIZE; ++x)
            {
                const float distance = distance_from(center, x, y);
                if (std::abs(distance - 12.0f) < 0.05f) continue;
                EXPECT_EQ(pixel(x, y).red() > 0, distance < 12.0f) << x << ", " << y;
            }
        }
    }

    // Test 3: a perspective camera inside the sphere sees it everywhere, at its real depth, also when mirrored
    for (const auto &[size, view_scale_x] : { std::pair(4.0f, 1.0f), std::pair(-4.0f, 1.0f), std::pair(4.0f, -1.0f) })
    {
        components::camera_matrices camera = perspective_camera();
        camera.view = glm::scale(glm::mat4(1.0f), glm::vec3(view_scale_x, 1.0f, 1.0f)) * camera.view;
        clear_target();
        draw(
            std::vector<shape_instance>{
                { in_front_of_camera(0.5f, glm::vec3(size)), colors::white(), shape::sphere },
                { in_front_of_camera(2.6f, glm::vec3(9.0f)), colors::red(), shape::rectangle },
                { in_front_of_camera(1.0f, glm::vec3(0.5f)), colors::blue(), shape::rectangle } },
            camera);
        for (int y = 0; y < TARGET_SIZE; ++y)
        {
            for (int x = 0; x < TARGET_SIZE; ++x)
            {
                const bool is_blue = x >= 24 && x < 40 && y >= 24 && y < 40;
                if (is_blue)
                {
                    EXPECT_EQ(pixel(x, y), colors::blue()) << x << ", " << y;
                }
                else
                {
                    EXPECT_GT(pixel(x, y).green(), 0) << x << ", " << y;
                }
            }
        }
    }

    // Test 4: a sphere around a camera that looks away from its center is still seen, one behind it is not
    for (float distance : { -1.0f, -3.0f })
    {
        clear_target();
        draw(std::vector<shape_instance>{ { in_front_of_camera(distance, glm::vec3(4.0f)), colors::white(),
                                            shape::sphere } },
             perspective_camera());
        EXPECT_EQ(pixel(32, 32).red() > 0, distance > -2.0f);
        EXPECT_EQ(pixel(2, 2).red() > 0, distance > -2.0f);
    }
}

//==============================================================================
//                        Boxes
//==============================================================================

TEST_F(ShapeBatchTests, BoxBlendedOnce)
{
    const glm::vec3 axis = glm::normalize(glm::vec3(1.0f, 2.0f, 3.0f));

    // Test 1: every side of the box faces the camera in one of the turns
    for (float angle : { 0.0f, 0.7f, 1.6f, 2.4f, 3.2f, 4.0f, 5.5f })
    {
        for (const glm::vec3 &scale : { glm::vec3(1.0f), glm::vec3(-1.0f), glm::vec3(-1.0f, 1.0f, 1.0f) })
        {
            expect_blended_once(shape::box, glm::scale(glm::rotate(at_pixel(32, 32, 30, -30.0f), angle, axis), scale),
                                pixel_camera());
            expect_blended_once(shape::box,
                                glm::scale(glm::rotate(in_front_of_camera(2.5f, glm::vec3(2.0f)), angle, axis), scale),
                                perspective_camera());
        }
    }

    // Test 2: a box with a zero scale axis, seen from both sides and under a rotated parent
    for (float angle : { 0.0f, 0.7f, 3.2f, 4.0f })
    {
        const glm::vec3 zero_axis{ 1.0f, 1.0f, 0.0f };
        const glm::mat4 orthographic = glm::scale(glm::rotate(at_pixel(32, 32, 30, -30.0f), angle, axis), zero_axis);
        const glm::mat4 perspective =
            glm::scale(glm::rotate(in_front_of_camera(2.5f, glm::vec3(2.0f)), angle, axis), zero_axis);
        for (float child_angle : { 0.0f, 0.9f })
        {
            expect_blended_once(shape::box, glm::rotate(orthographic, child_angle, axis), pixel_camera());
            expect_blended_once(shape::box, glm::rotate(perspective, child_angle, axis), perspective_camera());
        }
    }
}

TEST_F(ShapeBatchTests, BoxOnNearPlane)
{
    constexpr float center = TARGET_SIZE / 2.0f;
    constexpr float near_plane = CAMERA_POSITION.z - 0.1f;
    const color half_white(255, 255, 255, 128);
    const glm::mat4 world_turn =
        glm::rotate(glm::mat4(1.0f), glm::radians(90.0f), glm::normalize(glm::vec3(1.0f, 2.0f, 3.0f)));

    // Test 1: a box with its front corner cut off shows its inside there, behind a shape at the center
    for (const auto &[turn, view_scale_x] :
         { std::pair(glm::mat4(1.0f), 1.0f), std::pair(glm::mat4(1.0f), -1.0f), std::pair(world_turn, 1.0f) })
    {
        for (const glm::vec3 &scale : { glm::vec3(1.0f), glm::vec3(-1.0f, 1.0f, 1.0f) })
        {
            components::camera_matrices camera = pixel_camera();
            camera.view =
                glm::scale(glm::mat4(1.0f), glm::vec3(view_scale_x, 1.0f, 1.0f)) * camera.view * glm::inverse(turn);
            const float z = near_plane - 8.0f;
            const glm::mat4 box =
                glm::rotate(at_pixel(center, center, 30, z), glm::radians(45.0f), glm::vec3(0.0f, 1.0f, 0.0f));
            const auto expect_columns = [](float inner_half_width, int inner, int outer)
            {
                for (int y = 0; y < TARGET_SIZE; ++y)
                {
                    for (int x = 0; x < TARGET_SIZE; ++x)
                    {
                        const float from_center = std::abs(static_cast<float>(x) + 0.5f - center);
                        const bool is_box = from_center < 15.0f * std::sqrt(2.0f) && y >= 17 && y < 47;
                        const int expected = !is_box ? 0 : from_center < inner_half_width ? inner : outer;
                        EXPECT_NEAR(pixel(x, y).red(), expected, 1) << x << ", " << y;
                    }
                }
            };

            clear_target();
            draw(std::vector<shape_instance>{ { turn * glm::scale(box, scale), half_white, shape::box } }, camera);
            expect_columns(15.0f * std::sqrt(2.0f) - 8.0f, 128, 128);

            draw(std::vector<shape_instance>{ { turn * at_pixel(center, center, 60, z), colors::blue(),
                                                shape::rectangle } },
                 camera);
            expect_columns(15.0f * std::sqrt(2.0f) - 8.0f, 0, 128);
        }
    }

    // Test 2: a perspective camera inside the box sees it everywhere, blended once
    for (float size : { 4.0f, -4.0f })
    {
        const glm::mat4 model =
            glm::rotate(in_front_of_camera(0.5f, glm::vec3(size)), 0.7f, glm::vec3(0.0f, 1.0f, 0.0f));
        clear_target();
        draw(std::vector<shape_instance>{ { model, half_white, shape::box } }, perspective_camera());
        for (int y = 0; y < TARGET_SIZE; ++y)
            for (int x = 0; x < TARGET_SIZE; ++x)
                EXPECT_NEAR(pixel(x, y).red(), 128, 1) << x << ", " << y;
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

    // Test 3: list order is kept across 2D shapes, boxes and spheres, nearest first
    {
        clear_target();
        glDepthMask(GL_FALSE);
        draw(std::vector<shape_instance>{ { at_pixel(32, 32, 60, 0.0f), colors::red(), shape::rectangle },
                                          { at_pixel(32, 32, 50, -30.0f), colors::lime(), shape::sphere },
                                          { at_pixel(32, 32, 32, -40.0f), colors::blue(), shape::box },
                                          { at_pixel(32, 32, 24, -50.0f), colors::yellow(), shape::circle },
                                          { at_pixel(32, 32, 14, -60.0f), colors::red(), shape::sphere },
                                          { at_pixel(32, 32, 4, -70.0f), colors::cyan(), shape::box } });

        EXPECT_EQ(pixel(4, 4), colors::red());
        EXPECT_EQ(pixel(32, 10), color(0, 51, 0));
        EXPECT_EQ(pixel(17, 17), colors::blue());
        EXPECT_EQ(pixel(32, 22), colors::yellow());
        EXPECT_EQ(pixel(32, 26), color(51, 0, 0));
        EXPECT_EQ(pixel(32, 32), colors::cyan());
    }
}

//==============================================================================
//                        Camera
//==============================================================================

TEST_F(ShapeBatchTests, CameraFarFromOrigin)
{
    constexpr glm::vec3 far_away{ 1e6f, -1e6f, 1e6f };
    components::camera_matrices camera;
    camera.view = glm::translate(glm::mat4(1.0f), -far_away);
    camera.projection = glm::ortho(-0.1f, 0.1f, -0.1f, 0.1f, 0.1f, 100.0f);

    const glm::vec3 position = far_away - glm::vec3(0.0f, 0.0f, 10.0f);
    const glm::mat4 model = glm::scale(glm::translate(glm::mat4(1.0f), position), glm::vec3(0.1f));
    draw(std::vector<shape_instance>{ { model, colors::red(), shape::rectangle } }, camera);

    for (int y = 0; y < TARGET_SIZE; ++y)
    {
        for (int x = 0; x < TARGET_SIZE; ++x)
        {
            const bool is_inside = x >= 16 && x < 48 && y >= 16 && y < 48;
            EXPECT_EQ(pixel(x, y), is_inside ? colors::red() : colors::black()) << x << ", " << y;
        }
    }
}

TEST_F(ShapeBatchTests, FlippedProjection)
{
    const glm::vec3 axis = glm::normalize(glm::vec3(1.0f, 2.0f, 3.0f));
    for (const glm::vec3 &flip :
         { glm::vec3(1.0f, -1.0f, 1.0f), glm::vec3(-1.0f, 1.0f, 1.0f), glm::vec3(-1.0f, -1.0f, 1.0f) })
    {
        components::camera_matrices orthographic = pixel_camera();
        orthographic.projection = glm::scale(glm::mat4(1.0f), flip) * orthographic.projection;
        components::camera_matrices perspective = perspective_camera();
        perspective.projection = glm::scale(glm::mat4(1.0f), flip) * perspective.projection;

        // Test 1: a box hides a later shape that cuts through its center
        {
            clear_target();
            draw(std::vector<shape_instance>{ { glm::rotate(at_pixel(32, 32, 30, -30.0f), 0.7f, axis), colors::white(),
                                                shape::box },
                                              { at_pixel(32, 32, 60, -30.0f), colors::blue(), shape::rectangle } },
                 orthographic);
            EXPECT_EQ(pixel(32, 32), colors::white());
            EXPECT_EQ(pixel(4, 4), colors::blue());

            clear_target();
            draw(
                std::vector<shape_instance>{
                    { glm::rotate(in_front_of_camera(2.5f, glm::vec3(2.0f)), 0.7f, axis), colors::white(), shape::box },
                    { in_front_of_camera(2.5f, glm::vec3(4.5f)), colors::blue(), shape::rectangle } },
                perspective);
            EXPECT_EQ(pixel(32, 32), colors::white());
            EXPECT_EQ(pixel(4, 4), colors::blue());
        }

        // Test 2: a sphere cut by the near plane shows its inside, behind a shape at the center
        {
            const float z = CAMERA_POSITION.z - 0.1f - 12.0f;
            clear_target();
            draw(std::vector<shape_instance>{ { at_pixel(32, 32, 40, z), colors::white(), shape::sphere } },
                 orthographic);
            EXPECT_GT(pixel(32, 32).red(), 0);
            draw(std::vector<shape_instance>{ { at_pixel(32, 32, 10, z), colors::blue(), shape::rectangle } },
                 orthographic);
            EXPECT_EQ(pixel(32, 32), colors::blue());

            clear_target();
            draw(std::vector<shape_instance>{ { in_front_of_camera(0.5f, glm::vec3(4.0f)), colors::white(),
                                                shape::sphere } },
                 perspective);
            for (int y = 0; y < TARGET_SIZE; ++y)
                for (int x = 0; x < TARGET_SIZE; ++x)
                    EXPECT_GT(pixel(x, y).red(), 0) << x << ", " << y;
        }

        // Test 3: see-through boxes and spheres are blended once
        for (shape kind : { shape::box, shape::sphere })
        {
            expect_blended_once(kind, glm::rotate(at_pixel(32, 32, 30, -30.0f), 0.7f, axis), orthographic);
            expect_blended_once(kind, glm::rotate(in_front_of_camera(2.5f, glm::vec3(2.0f)), 0.7f, axis), perspective);
        }
    }
}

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
