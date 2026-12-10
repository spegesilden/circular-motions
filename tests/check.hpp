#pragma once

#include <cmath>
#include <cstdio>

// The whole test framework: CHECK, CHECK_NEAR, and Finish() for main to return. Failures print
// file:line and the values, and keep going, so one run shows everything that is wrong.

namespace cm::test {

inline int failures = 0;

inline void Check(bool ok, const char* expr, const char* file, int line) {
  if (!ok) {
    failures++;
    std::fprintf(stderr, "FAIL %s:%d: %s\n", file, line, expr);
  }
}

inline void CheckNear(double got, double want, double tol, const char* expr, const char* file,
                      int line) {
  if (!(std::abs(got - want) <= tol)) {
    failures++;
    std::fprintf(stderr, "FAIL %s:%d: %s: got %.17g, want %.17g (tol %g, off by %.3g)\n", file,
                 line, expr, got, want, tol, got - want);
  }
}

inline int Finish() {
  if (failures) {
    std::fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
  }
  std::printf("ok\n");
  return 0;
}

}  // namespace cm::test

#define CHECK(cond) ::cm::test::Check((cond), #cond, __FILE__, __LINE__)
#define CHECK_NEAR(got, want, tol) \
  ::cm::test::CheckNear((got), (want), (tol), #got " ~ " #want, __FILE__, __LINE__)
