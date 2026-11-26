#include "michaelserve/version.hpp"

#include <gtest/gtest.h>

TEST(Version, IsNonEmpty) { EXPECT_FALSE(michaelserve::version().empty()); }
