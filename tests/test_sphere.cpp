#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "check.hpp"
#include "cm/sphere.hpp"

namespace {

double Length(cm::Vec3 v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

const cm::SphereCurve kCurves[] = {{1, 1, 1}, {1, 12, 2.5}, {3, 7, 1}, {2, -5, 0.75}, {4, 4, 3}};

void EveryPointIsOnTheSphere() {
  for (const cm::SphereCurve& c : kCurves) {
    for (const cm::Vec3& v : cm::Trace(c, 500)) CHECK_NEAR(Length(v), c.radius, 1e-12);
  }
}

void StartsAtTheNorthPole() {
  for (const cm::SphereCurve& c : kCurves) {
    const cm::Vec3 v = cm::Position(c, 0);
    CHECK_NEAR(v.x, 0, 1e-15);
    CHECK_NEAR(v.y, 0, 1e-15);
    CHECK_NEAR(v.z, c.radius, 1e-15);
  }
}

void OnePassReachesTheSouthPoleHalfway() {
  const cm::SphereCurve c{1, 12, 2};
  const cm::Vec3 v = cm::Position(c, 0.5);
  CHECK_NEAR(v.x, 0, 1e-12);
  CHECK_NEAR(v.y, 0, 1e-12);
  CHECK_NEAR(v.z, -2, 1e-12);
}

void ClosesAtOne() {
  for (const cm::SphereCurve& c : kCurves) {
    const cm::Vec3 a = cm::Position(c, 0), b = cm::Position(c, 1);
    CHECK_NEAR(b.x, a.x, 1e-12);
    CHECK_NEAR(b.y, a.y, 1e-12);
    CHECK_NEAR(b.z, a.z, 1e-12);
  }
}

void ShadowIsTheViewFromAbove() {
  for (const cm::SphereCurve& c : kCurves) {
    const cm::Epicycle e = cm::Shadow(c);
    CHECK(e.arms.size() == 2);
    CHECK_NEAR(cm::Reach(e), c.radius, 1e-15);
    for (int i = 0; i <= 400; i++) {
      const double t = i / 400.0;
      const cm::Vec3 v = cm::Position(c, t);
      const cm::Vec2 s = cm::Position(e, t);
      CHECK_NEAR(s.x, v.x, 1e-12);
      CHECK_NEAR(s.y, v.y, 1e-12);
    }
    // The two frequencies differ by 2p, so the shadow has 2p-fold symmetry.
    CHECK(cm::SymmetryOrder(e) == 2 * std::abs(c.p));
  }
}

void TraceSamples() {
  const cm::SphereCurve c{3, 7, 1};
  const auto pts = cm::Trace(c, 256);
  CHECK(pts.size() == 256);
  CHECK_NEAR(pts[64].z, cm::Position(c, 0.25).z, 0);  // a multiple of kExactEvery: exact
}

// As the epicycle's: close everywhere, by a bound that grows with the faster of p and q, and exact
// every kExactEvery samples.
void TraceRotatesClose() {
  for (const cm::SphereCurve c : {cm::SphereCurve{3, 7, 1}, cm::SphereCurve{1, 12, 2.5},
                                  cm::SphereCurve{-4, 9, 1}, cm::SphereCurve{97, 300, 1}}) {
    for (std::size_t n : {1u, 63u, 64u, 1000u, 200003u}) {
      const auto pts = cm::Trace(c, n);
      CHECK(pts.size() == n);
      double worst = 0;
      for (std::size_t i = 0; i < n; i++) {
        const cm::Vec3 p = cm::Position(c, static_cast<double>(i) / static_cast<double>(n));
        worst = std::fmax(worst, std::fmax(std::abs(pts[i].x - p.x),
                                           std::fmax(std::abs(pts[i].y - p.y),
                                                     std::abs(pts[i].z - p.z))));
        if (i % cm::kExactEvery == 0) {
          CHECK(pts[i].x == p.x && pts[i].y == p.y && pts[i].z == p.z);
        }
      }
      const int fastest = std::max(std::abs(c.p), std::abs(c.q));
      CHECK_NEAR(worst, 0, 4e-15 * c.radius * (1 + fastest));
    }
  }
}

void PartialTraceIsAPrefix() {
  const cm::SphereCurve c{3, 7, 1.5};
  const std::size_t n = 300;
  const auto full = cm::Trace(c, n);
  for (double t_end : {0.0, 0.01, 0.5, 0.77, 1.0}) {
    const auto part = cm::Trace(c, n, t_end);
    CHECK(!part.empty() && part.size() <= n + 1);
    for (std::size_t i = 0; i + 1 < part.size(); i++) {
      CHECK(part[i].x == full[i].x && part[i].y == full[i].y && part[i].z == full[i].z);
      CHECK(static_cast<double>(i) / n < t_end);
    }
    CHECK(part.back().z == cm::Position(c, t_end).z);
    CHECK(part.back().x == cm::Position(c, t_end).x);
  }
  CHECK(cm::Trace(c, n, 1).size() == n + 1);
  CHECK(cm::Trace(c, n, 0).size() == 1);
  CHECK_NEAR(cm::Trace(c, n, 0).back().z, c.radius, 1e-15);  // the pen starts at the north pole
}

}  // namespace

int main() {
  EveryPointIsOnTheSphere();
  StartsAtTheNorthPole();
  OnePassReachesTheSouthPoleHalfway();
  ClosesAtOne();
  ShadowIsTheViewFromAbove();
  TraceSamples();
  TraceRotatesClose();
  PartialTraceIsAPrefix();
  return cm::test::Finish();
}
