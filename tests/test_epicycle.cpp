#include <cmath>
#include <algorithm>
#include <cstddef>
#include <cstdlib>

#include "check.hpp"
#include "cm/epicycle.hpp"

namespace {

constexpr double kTau = 6.28318530717958647692;

cm::Vec2 Rotate(cm::Vec2 p, double turns) {
  const double c = std::cos(kTau * turns), s = std::sin(kTau * turns);
  return {c * p.x - s * p.y, s * p.x + c * p.y};
}

void SingleArmIsACircle() {
  const cm::Epicycle e{{{2, 1, 0}}};
  CHECK_NEAR(cm::Position(e, 0).x, 2, 1e-12);
  CHECK_NEAR(cm::Position(e, 0).y, 0, 1e-12);
  CHECK_NEAR(cm::Position(e, 0.25).x, 0, 1e-12);
  CHECK_NEAR(cm::Position(e, 0.25).y, 2, 1e-12);
  // Phase is in turns: a quarter-turn phase starts where t = 0.25 would.
  const cm::Epicycle shifted{{{2, 1, 0.25}}};
  CHECK_NEAR(cm::Position(shifted, 0).y, 2, 1e-12);
}

void ClosesAtOne() {
  const auto e = cm::Parse("1:1 0.5:-7 0.25:17:0.1");
  CHECK(e.has_value());
  const cm::Vec2 a = cm::Position(*e, 0), b = cm::Position(*e, 1);
  CHECK_NEAR(a.x, b.x, 1e-12);
  CHECK_NEAR(a.y, b.y, 1e-12);
}

void SymmetryOrderMatchesTheFigure() {
  // Frequencies 1, -7, 17: differences 8 and 16, so 8-fold.
  const auto e = cm::Parse("1:1 0.5:-7 0.25:17");
  CHECK(cm::SymmetryOrder(*e) == 8);
  // Turning the figure by 1/8 turn lands every point back on the curve: P(t + 1/8) is P(t)
  // rotated by base_frequency / 8 turns.
  for (int i = 0; i < 50; i++) {
    const double t = i / 50.0;
    const cm::Vec2 want = Rotate(cm::Position(*e, t), 1.0 / 8);
    const cm::Vec2 got = cm::Position(*e, t + 1.0 / 8);
    CHECK_NEAR(got.x, want.x, 1e-12);
    CHECK_NEAR(got.y, want.y, 1e-12);
  }
  CHECK(cm::SymmetryOrder(*cm::Parse("1:3")) == 0);       // a circle
  CHECK(cm::SymmetryOrder(*cm::Parse("1:1 0:9 1:4")) == 3);  // zero-radius arm ignored
}

void Parsing() {
  CHECK(!cm::Parse("").has_value());
  CHECK(!cm::Parse("1").has_value());
  CHECK(!cm::Parse("1:x").has_value());
  CHECK(!cm::Parse("1:2:").has_value());
  CHECK(!cm::Parse("1:2.5").has_value());
  const auto e = cm::Parse("  1.5:-3:0.5   2:4 ");
  CHECK(e && e->arms.size() == 2);
  CHECK_NEAR(e->arms[0].radius, 1.5, 0);
  CHECK(e->arms[0].frequency == -3);
  CHECK_NEAR(e->arms[0].phase, 0.5, 0);
  CHECK_NEAR(cm::Reach(*e), 3.5, 1e-15);
}

void FormatRoundTrips() {
  CHECK(cm::Format(*cm::Parse("1:1 0.5:-7 0.25:17")) == "1:1 0.5:-7 0.25:17");
  CHECK(cm::Format(*cm::Parse(" 1.50:3:0  0.1:-2:0.25")) == "1.5:3 0.1:-2:0.25");
  // Values no short decimal holds still come back exactly.
  const cm::Epicycle e{{{1.0 / 3, 4, 0.1 + 0.2}, {2e-9, -11, -0.25}, {0, 0, 0}}};
  const auto back = cm::Parse(cm::Format(e));
  CHECK(back && back->arms.size() == e.arms.size());
  for (std::size_t i = 0; back && i < e.arms.size(); i++) {
    CHECK(back->arms[i].radius == e.arms[i].radius);
    CHECK(back->arms[i].frequency == e.arms[i].frequency);
    CHECK(back->arms[i].phase == e.arms[i].phase);
  }
}

void TraceSamples() {
  const auto e = cm::Parse("1:1 0.3:5");
  const auto pts = cm::Trace(*e, 256);
  CHECK(pts.size() == 256);
  CHECK_NEAR(pts[64].x, cm::Position(*e, 0.25).x, 0);  // a multiple of kExactEvery: exact
  CHECK_NEAR(pts[64].y, cm::Position(*e, 0.25).y, 0);
}

// The rotation between exact samples stays on Position's curve, at high frequencies and odd sample
// counts, and every kExactEvery-th sample is Position's exactly. The bound grows with the highest
// frequency because Position's own does: its angle 2 pi f t is rounded before the cos, which at
// f = 1000 is already about 1.4e-12 of the reach.
void TraceRotatesClose() {
  for (const char* spec : {"1:1 0.5:-7 0.25:17", "1:3:0.1 0.7:-11:0.3 0.2:40 0.05:-123:0.9",
                           "2:5", "1:1000 1:-999:0.5"}) {
    const auto e = cm::Parse(spec);
    for (std::size_t n : {1u, 63u, 64u, 1000u, 200003u}) {
      const auto pts = cm::Trace(*e, n);
      CHECK(pts.size() == n);
      double worst = 0;
      for (std::size_t i = 0; i < n; i++) {
        const cm::Vec2 p = cm::Position(*e, static_cast<double>(i) / static_cast<double>(n));
        worst = std::fmax(worst, std::fmax(std::abs(pts[i].x - p.x), std::abs(pts[i].y - p.y)));
        if (i % cm::kExactEvery == 0) CHECK(pts[i].x == p.x && pts[i].y == p.y);
      }
      int fastest = 0;
      for (const cm::Arm& a : e->arms) fastest = std::max(fastest, std::abs(a.frequency));
      CHECK_NEAR(worst, 0, 4e-15 * cm::Reach(*e) * (1 + fastest));
    }
  }
}

void JointsEndAtThePen() {
  const auto e = cm::Parse("1:1 0.5:-7 0.25:17:0.1 0.8:3");
  for (int i = 0; i <= 40; i++) {
    const double t = i / 40.0;
    const auto j = cm::Joints(*e, t);
    CHECK(j.size() == e->arms.size() + 1);
    CHECK(j.front().x == 0 && j.front().y == 0);
    CHECK(j.back().x == cm::Position(*e, t).x);
    CHECK(j.back().y == cm::Position(*e, t).y);
    for (std::size_t k = 0; k < e->arms.size(); k++) {
      CHECK_NEAR(std::hypot(j[k + 1].x - j[k].x, j[k + 1].y - j[k].y), e->arms[k].radius, 1e-12);
    }
  }
}

void PartialTraceIsAPrefix() {
  const auto e = cm::Parse("1:1 0.5:-7 0.25:17");
  const std::size_t n = 200;
  const auto full = cm::Trace(*e, n);
  for (double t_end : {0.0, 0.001, 0.005, 0.25, 0.3337, 0.999, 1.0}) {
    const auto part = cm::Trace(*e, n, t_end);
    // Every sample strictly before t_end, then the pen.
    std::size_t want = 0;
    while (want < n && static_cast<double>(want) / n < t_end) want++;
    CHECK(part.size() == want + 1);
    for (std::size_t i = 0; i + 1 < part.size(); i++) {
      CHECK(part[i].x == full[i].x && part[i].y == full[i].y);
    }
    CHECK(part.back().x == cm::Position(*e, t_end).x);
    CHECK(part.back().y == cm::Position(*e, t_end).y);
  }
  // At t_end = 1 the whole trace and the closing point; at 0 just the start.
  CHECK(cm::Trace(*e, n, 1).size() == n + 1);
  CHECK_NEAR(cm::Trace(*e, n, 1).back().x, full.front().x, 1e-12);
  CHECK(cm::Trace(*e, n, 0).size() == 1);
  // Out of range is clamped.
  CHECK(cm::Trace(*e, n, -0.5).size() == 1);
  CHECK(cm::Trace(*e, n, 2).size() == n + 1);
}

}  // namespace

int main() {
  SingleArmIsACircle();
  ClosesAtOne();
  SymmetryOrderMatchesTheFigure();
  Parsing();
  FormatRoundTrips();
  TraceSamples();
  TraceRotatesClose();
  JointsEndAtThePen();
  PartialTraceIsAPrefix();
  return cm::test::Finish();
}
