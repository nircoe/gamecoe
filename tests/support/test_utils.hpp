#pragma once

#include <gamecoe/component/transform.hpp>
#include <gamecoe/entity/command_buffer.hpp>
#include <gamecoe/entity/entities.hpp>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/epsilon.hpp>
#include <glm/gtc/quaternion.hpp>
#include <gtest/gtest.h>
#include <algorithm>
#include <cstdlib>
#include <string_view>
#include <tuple>
#include <vector>
// GAMECOE_REQUIRE_GL=1 turns a skip into a failure, for machines that must have a GL context
#define SKIP_IF_NOT(condition, message)                                                                                \
    do                                                                                                                 \
    {                                                                                                                  \
        if (!(condition))                                                                                              \
        {                                                                                                              \
            if (test_utils::gl_required())                                                                             \
            {                                                                                                          \
                GTEST_FAIL() << message;                                                                               \
            }                                                                                                          \
            GTEST_SKIP() << message;                                                                                   \
        }                                                                                                              \
    } while (0)

namespace test_utils
{
    inline bool gl_required()
    {
// MSVC rejects std::getenv under /WX
#ifdef _MSC_VER
    #pragma warning(suppress : 4996)
#endif
        const char *value = std::getenv("GAMECOE_REQUIRE_GL");
        return value && std::string_view(value) == "1";
    }

    // A visible window can fail to create on headless CI (e.g. macOS runners); an invisible
    // GL context still works fine there.
    inline void init_headless_gl()
    {
        glfwInit();
        glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    }

    // Fatally asserts mgr has exactly one entity, then writes its handle to out (for tests that flush one spawn and
    // need its real handle). Callers MUST wrap the call in ASSERT_NO_FATAL_FAILURE(...) - a fatal assert inside this
    // helper only unwinds this function, not the caller's TEST_F.
    inline void sole_entity(gamecoe::entities &mgr, gamecoe::entity &out)
    {
        ASSERT_EQ(mgr.size(), 1u) << "test_utils::sole_entity(): expected exactly one entity in mgr";
        out = gamecoe::entity::invalid();
        mgr.for_each_all<gamecoe::components::transform>(
            [&out](gamecoe::entity ent, [[maybe_unused]] const gamecoe::components::transform &tr) { out = ent; });
    }

    template <typename T>
    bool has(const std::vector<T> &values, const T &value)
    {
        return std::find(values.begin(), values.end(), value) != values.end();
    }

    template <typename View>
    std::vector<gamecoe::entity> entities_of(View &&view)
    {
        std::vector<gamecoe::entity> out;
        for (auto item : view)
            out.push_back(std::get<0>(item));
        return out;
    }

    inline std::vector<gamecoe::entity> sorted(std::vector<gamecoe::entity> list)
    {
        std::sort(list.begin(), list.end());
        return list;
    }

    inline void expect_vec3_near(const glm::vec3 &actual, const glm::vec3 &expected, float epsilon = 1e-5f)
    {
        EXPECT_NEAR(actual.x, expected.x, epsilon);
        EXPECT_NEAR(actual.y, expected.y, epsilon);
        EXPECT_NEAR(actual.z, expected.z, epsilon);
    }

    inline void expect_vec4_near(const glm::vec4 &actual, const glm::vec4 &expected, float epsilon = 1e-5f)
    {
        EXPECT_NEAR(actual.x, expected.x, epsilon);
        EXPECT_NEAR(actual.y, expected.y, epsilon);
        EXPECT_NEAR(actual.z, expected.z, epsilon);
        EXPECT_NEAR(actual.w, expected.w, epsilon);
    }

    inline void expect_quat_near(const glm::quat &actual, const glm::quat &expected, float epsilon = 1e-5f)
    {
        EXPECT_NEAR(actual.w, expected.w, epsilon);
        EXPECT_NEAR(actual.x, expected.x, epsilon);
        EXPECT_NEAR(actual.y, expected.y, epsilon);
        EXPECT_NEAR(actual.z, expected.z, epsilon);
    }

    inline void expect_mat4_near(const glm::mat4 &actual, const glm::mat4 &expected, float epsilon = 1e-5f)
    {
        for (int col = 0; col < 4; ++col)
            for (int row = 0; row < 4; ++row)
                EXPECT_NEAR(actual[col][row], expected[col][row], epsilon);
    }

    inline gamecoe::components::transform at(float x, float y = 0.0f, float z = 0.0f)
    {
        gamecoe::components::transform t;
        t.position = glm::vec3(x, y, z);
        return t;
    }

    inline gamecoe::components::transform rotated_at(glm::vec3 position, float degrees, glm::vec3 axis)
    {
        gamecoe::components::transform t;
        t.position = position;
        t.rotation = glm::angleAxis(glm::radians(degrees), glm::normalize(axis));
        return t;
    }

    inline void build_empty_scene(gamecoe::command_buffer &) { }

    inline bool quat_near(const glm::quat &a, const glm::quat &b, float epsilon = 1e-4f)
    {
        return glm::all(glm::epsilonEqual(a, b, epsilon));
    }
} // namespace test_utils
