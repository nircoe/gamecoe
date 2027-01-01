#include <gtest/gtest.h>

namespace
{
    class death_test_environment : public ::testing::Environment
    {
    public:
        // Forked death tests copy the threads GLFW or logcoe started, and a lock one of them holds
        // can hang the child. threadsafe runs the binary again instead.
        void SetUp() override { GTEST_FLAG_SET(death_test_style, "threadsafe"); }
    };

    // Google Test owns and deletes it
    [[maybe_unused]] ::testing::Environment *const g_death_test_environment =
        ::testing::AddGlobalTestEnvironment(new death_test_environment);
} // namespace
