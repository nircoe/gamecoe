#include <gamecoe/utils/env.hpp>
#include <gtest/gtest.h>
#include <testcoe.hpp>

using namespace gamecoe;

//==============================================================================
//                 EnvTests - Environment variable reading tests
//==============================================================================

TESTCOE_DESCRIBE_SUITE(EnvTests, "Environment variable reading tests");
class EnvTests : public ::testing::Test
{
};

//==============================================================================
//                            Set and Unset Variables
//==============================================================================

TEST_F(EnvTests, GetEnv)
{
    // Test 1: a set variable returns its value (PATH is set on every platform)
    {
        auto value = internal::get_env("PATH");
        ASSERT_TRUE(value.has_value());
        EXPECT_FALSE(value->empty());
    }

    // Test 2: an unset variable returns nullopt
    {
        EXPECT_FALSE(internal::get_env("GAMECOE_UNSET_VARIABLE").has_value());
    }
}
