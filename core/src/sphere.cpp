#include "cm/sphere.hpp"

#include <algorithm>
#include <cmath>

namespace cm {

namespace {
constexpr double kTau = 6.28318530717958647692;
}  // namespace

Vec3 Position(const SphereCurve& c, double t) {
  const double theta = kTau * c.p * t;
  const double phi = kTau * c.q * t;
  const double s = std::sin(theta);
  return {c.radius * s * std::cos(phi), c.radius * s * std::sin(phi), c.radius * std::cos(theta)};
}

std::vector<Vec3> Trace(const SphereCurve& c, std::size_t samples) {
  std::vector<Vec3> out;
  out.reserve(samples);
  for (std::size_t i = 0; i < samples; i++) {
    out.push_back(Position(c, static_cast<double>(i) / static_cast<double>(samples)));
  }
  return out;
}

std::vector<Vec3> Trace(const SphereCurve& c, std::size_t samples, double t_end) {
  t_end = std::clamp(t_end, 0.0, 1.0);
  std::vector<Vec3> out;
  for (std::size_t i = 0; i < samples; i++) {
    const double t = static_cast<double>(i) / static_cast<double>(samples);
    if (!(t < t_end)) break;
    out.push_back(Position(c, t));
  }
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
