#include <limits>

TEST(ds_test_framework_compares_fractional_values) {
  linn::reset();
  CHECK(linnEqual(70.5, 70.5));
  CHECK(!linnEqual(70.0, 70.5));
  CHECK(!linnEqual(70, 70.5));
  CHECK(linnEqual(70, 70.0));
  CHECK(linnNear(130.505, 130.5, 0.01));
  CHECK(!linnNear(130.55, 130.5, 0.01));
  CHECK(!linnNear(130.5, 130.5, -0.01));
  double nan = std::numeric_limits<double>::quiet_NaN();
  double infinity = std::numeric_limits<double>::infinity();
  CHECK(!linnEqual(nan, nan));
  CHECK(!linnNear(nan, 0.0, 1.0));
  CHECK(linnNear(infinity, infinity, 0.0));
  CHECK(!linnNear(infinity, 0.0, 1.0));
  CHECK(!linnNear((std::numeric_limits<long long>::min)(), (std::numeric_limits<long long>::max)(), 1));
  CHECK(linnNear((std::numeric_limits<long long>::min)(), (std::numeric_limits<long long>::min)() + 1, 1));
  int calls = 0;
  CHECK_EQ(calls++, 0);
  CHECK_EQ(calls, 1);
  CHECK_NEAR(calls++, 1, 0);
  CHECK_EQ(calls, 2);
}
