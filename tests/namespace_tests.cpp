#include <gamecoe.hpp>
#include <gtest/gtest.h>
#include <testcoe.hpp>
#include <cstdlib>
#include <ctime>

using namespace gamecoe;

//==============================================================================
//                 NamespaceTests - using namespace gamecoe
//==============================================================================

TESTCOE_DESCRIBE_SUITE(NamespaceTests, "Namespace name clash tests");
class NamespaceTests : public ::testing::Test
{
};

//==============================================================================
//                            Standard Names
//==============================================================================

TEST_F(NamespaceTests, StandardNamesDontClash)
{
    // Test 1: the C time() function can still be called unqualified
    {
        std::srand(static_cast<unsigned>(time(nullptr)));
    }
}
