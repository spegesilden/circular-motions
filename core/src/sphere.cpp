#include "cm/sphere.hpp"

#include <algorithm>
#include <cmath>

namespace cm {

namespace {
constexpr double kTau = 6.28318530717958647692;

// The first `count` samples of a `samples`-point trace by rotation, as the epicycle's TraceInto:
// theta and phi each turn by a fixed step per sample, and every kExactEvery-th sample takes
// Position's own cos and sin again.
void TraceInto(const SphereCurve& c, std::size_t samples, std::size_t count,
               std::vector<Vec3>* out) {
  const double n = static_cast<double>(samples);
  const double dt_c = std::cos(kTau * c.p / n), dt_s = std::sin(kTau * c.p / n);
  const double dp_c = std::cos(kTau * c.q / n), dp_s = std::sin(kTau * c.q / n);
  double ct = 1, st = 0, cp = 1, sp = 0;
  out->reserve(out->size() + count);
  for (std::size_t i = 0; i < count; i++) {
    if (i % kExactEvery == 0) {
      const double t = static_cast<double>(i) / n;
      const double theta = kTau * c.p * t, phi = kTau * c.q * t;
      ct = std::cos(theta), st = std::sin(theta);
      cp = std::cos(phi), sp = std::sin(phi);
    }
    out->push_back({c.radius * st * cp, c.radius * st * sp, c.radius * ct});
    const double next_ct = ct * dt_c - st * dt_s;
    st = st * dt_c + ct * dt_s;
    ct = next_ct;
    const double next_cp = cp * dp_c - sp * dp_s;
    sp = sp * dp_c + cp * dp_s;
    cp = next_cp;
  }
}
}  // namespace

Vec3 Position(const SphereCurve& c, double t) {
  const double theta = kTau * c.p * t;
  const double phi = kTau * c.q * t;
  const double s = std::sin(theta);
  return {c.radius * s * std::cos(phi), c.radius * s * std::sin(phi), c.radius * std::cos(theta)};
}

std::vector<Vec3> Trace(const SphereCurve& c, std::size_t samples) {
  std::vector<Vec3> out;
  TraceInto(c, samples, samples, &out);
  return out;
}

std::vector<Vec3> Trace(const SphereCurve& c, std::size_t samples, double t_end) {
  t_end = std::clamp(t_end, 0.0, 1.0);
  // The samples before the pen by the full Trace's own arithmetic, so they are its prefix exactly.
  std::size_t count = 0;
  while (count < samples && static_cast<double>(count) / static_cast<double>(samples) < t_end) {
    count++;
  }
  std::vector<Vec3> out;
  TraceInto(c, samples, count, &out);
  out.push_back(Position(c, t_end));
  return out;
}

// sin(theta) cos(phi) = (sin(theta + phi) + sin(theta - phi)) / 2
// sin(theta) sin(phi) = (cos(theta - phi) - cos(theta + phi)) / 2
// An arm at frequency f with phase -1/4 draws (sin, -cos) of 2 pi f t; with phase +1/4, (-sin, cos).
Epicycle Shadow(const SphereCurve& c) {
  const double r = c.radius / 2;
  return Epicycle{{{r, c.q + c.p, -0.25}, {r, c.q - c.p, 0.25}}};
}

}  // namespace cm
