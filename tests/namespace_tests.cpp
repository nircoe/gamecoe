#include <gamecoe.hpp>
#include <gtest/gtest.h>
#include <cstdlib>
#include <ctime>

using namespace gamecoe;

//==============================================================================
//                 NamespaceTests - using namespace gamecoe
//==============================================================================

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
