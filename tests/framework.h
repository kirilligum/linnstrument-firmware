/*
Copyright 2026 Roger Linn Design (https://www.rogerlinndesign.com)

Licensed under the Apache License, Version 2.0 (the "License");
you may not use this file except in compliance with the License.
You may obtain a copy of the License at

    http://www.apache.org/licenses/LICENSE-2.0

Unless required by applicable law or agreed to in writing, software
distributed under the License is distributed on an "AS IS" BASIS,
WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
See the License for the specific language governing permissions and
limitations under the License.
*/
// Self-registering test cases and checks, no dependencies. Every test file is compiled into the
// same translation unit as the sketch, so tests call firmware functions and read globals directly.
#ifndef LINN_TESTS_FRAMEWORK_H
#define LINN_TESTS_FRAMEWORK_H

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <type_traits>

struct LinnTest {
  const char* name;
  void (*run)();
  LinnTest* next;
};

extern LinnTest* linnTests;
extern int linnChecks;
extern int linnFailures;

struct LinnTestRegistration {
  LinnTest test;
  LinnTestRegistration(const char* name, void (*run)()) {
    test.name = name;
    test.run = run;
    test.next = linnTests;
    linnTests = &test;
  }
};

#define TEST(name)                                           \
  static void linn_test_##name();                            \
  static LinnTestRegistration linn_reg_##name(#name, linn_test_##name); \
  static void linn_test_##name()

#define CHECK(condition)                                                        \
  do {                                                                          \
    ++linnChecks;                                                               \
    if (!(condition)) {                                                         \
      ++linnFailures;                                                           \
      std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #condition);        \
    }                                                                           \
  } while (0)

template <typename A, typename B>
struct LinnFloatingComparison {
  static const bool value = std::is_floating_point<A>::value || std::is_floating_point<B>::value;
};

template <typename A, typename B>
typename std::enable_if<!LinnFloatingComparison<A, B>::value, bool>::type
linnEqual(A actual, B expected) { return (long long)actual == (long long)expected; }

template <typename A, typename B>
typename std::enable_if<LinnFloatingComparison<A, B>::value, bool>::type
linnEqual(A actual, B expected) { return (long double)actual == (long double)expected; }

template <typename A, typename B>
typename std::enable_if<!LinnFloatingComparison<A, B>::value>::type
linnPrintEqual(A actual, B expected) {
  std::printf("  (got %lld, expected %lld)\n", (long long)actual, (long long)expected);
}

template <typename A, typename B>
typename std::enable_if<LinnFloatingComparison<A, B>::value>::type
linnPrintEqual(A actual, B expected) {
  std::printf("  (got %.17Lg, expected %.17Lg)\n", (long double)actual, (long double)expected);
}

template <typename A, typename B, typename T>
typename std::enable_if<!LinnFloatingComparison<A, B>::value && !std::is_floating_point<T>::value, bool>::type
linnNear(A actual, B expected, T tolerance) {
  long long a = (long long)actual, b = (long long)expected, t = (long long)tolerance;
  unsigned long long difference = a >= b ? (unsigned long long)a - (unsigned long long)b :
                                           (unsigned long long)b - (unsigned long long)a;
  return t >= 0 && difference <= (unsigned long long)t;
}

template <typename A, typename B, typename T>
typename std::enable_if<LinnFloatingComparison<A, B>::value || std::is_floating_point<T>::value, bool>::type
linnNear(A actual, B expected, T tolerance) {
  long double a = (long double)actual, b = (long double)expected, t = (long double)tolerance;
  return t >= 0 && (a == b || std::fabs(a - b) <= t);
}

template <typename A, typename B>
void linnCheckEqual(A actual, B expected, const char* file, int line, const char* a, const char* b) {
  ++linnChecks;
  if (!linnEqual(actual, expected)) {
    ++linnFailures;
    std::printf("  FAIL %s:%d  %s == %s", file, line, a, b);
    linnPrintEqual(actual, expected);
  }
}

template <typename A, typename B, typename T>
void linnCheckNear(A actual, B expected, T tolerance, const char* file, int line, const char* a, const char* b) {
  ++linnChecks;
  if (!linnNear(actual, expected, tolerance)) {
    ++linnFailures;
    std::printf("  FAIL %s:%d  %s within %.17Lg of %s (got %.17Lg, expected %.17Lg)\n",
                file, line, a, (long double)tolerance, b, (long double)actual, (long double)expected);
  }
}

#define CHECK_EQ(actual, expected) do { \
  auto linnA = (actual); auto linnB = (expected); \
  linnCheckEqual(linnA, linnB, __FILE__, __LINE__, #actual, #expected); \
} while (0)
#define CHECK_NEAR(actual, expected, tolerance) do { \
  auto linnA = (actual); auto linnB = (expected); auto linnT = (tolerance); \
  linnCheckNear(linnA, linnB, linnT, __FILE__, __LINE__, #actual, #expected); \
} while (0)

#endif
