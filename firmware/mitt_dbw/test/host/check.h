// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// Minimal checks for the g++ host tests (06 §7). One binary per test_*.cpp; its exit code is the
// result. Usage:
//   void test_something() { CHECK(a == b); }
//   int main() { RUN_TEST(test_something); return TestSummary("test_file"); }

#pragma once

#include <stdio.h>

namespace mitt::test {

inline int g_checks = 0;
inline int g_failed_checks = 0;
inline int g_tests = 0;
inline int g_failed_tests = 0;

}  // namespace mitt::test

#define CHECK(cond)                                                            \
  do {                                                                         \
    ++::mitt::test::g_checks;                                                  \
    if (!(cond)) {                                                             \
      ++::mitt::test::g_failed_checks;                                         \
      fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
    }                                                                          \
  } while (0)

#define RUN_TEST(fn)                                                    \
  do {                                                                  \
    const int failed_before = ::mitt::test::g_failed_checks;            \
    fn();                                                               \
    ++::mitt::test::g_tests;                                            \
    const bool passed = ::mitt::test::g_failed_checks == failed_before; \
    if (!passed) ++::mitt::test::g_failed_tests;                        \
    printf("  %s %s\n", passed ? "PASS" : "FAIL", #fn);                 \
  } while (0)

// Prints "<name>: T tests (F failed), C checks (X failed)" and returns the exit code.
inline int TestSummary(const char* name) {
  printf("%s: %d tests (%d failed), %d checks (%d failed)\n", name, ::mitt::test::g_tests,
         ::mitt::test::g_failed_tests, ::mitt::test::g_checks, ::mitt::test::g_failed_checks);
  return ::mitt::test::g_failed_checks == 0 ? 0 : 1;
}
