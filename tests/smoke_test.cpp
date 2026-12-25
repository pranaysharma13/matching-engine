#include <gtest/gtest.h>

TEST(Smoke, BuildsAsCpp20) {
    EXPECT_GE(__cplusplus, 202002L);
}
