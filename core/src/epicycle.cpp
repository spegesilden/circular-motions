#include "cm/epicycle.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <numeric>
#include <sstream>

namespace cm {

namespace {
constexpr double kTau = 6.28318530717958647692;

// %.15g reads well (0.1, not 0.10000000000000001); %.17g when 15 digits do not give x back.
void AppendNumber(std::string& out, double x) {
  char buf[32];
  std::snprintf(buf, sizeof buf, "%.15g", x);
  if (std::strtod(buf, nullptr) != x) std::snprintf(buf, sizeof buf, "%.17g", x);
  out += buf;
}

// The first `count` samples of an `samples`-point trace, t = i / samples, by ROTATION: from one
// sample to the next every arm turns by the same angle, so its (cos, sin) is the last one rotated
// by that step -- four multiplies and two adds, where Position spends a cos and a sin. Rounding
// would build up along a long run, so every kExactEvery-th sample takes Position's own cos and
// sin again: those samples are Position's exactly, and the rest within about 1e-14 of the reach
// (test_epicycle). About eight times faster than Position per sample at 2,000,000 samples.
void TraceInto(const Epicycle& e, std::size_t samples, std::size_t count, std::vector<Vec2>* out) {
  const std::size_t arms = e.arms.size();
  std::vector<double> step_c(arms), step_s(arms), c(arms), s(arms);
  for (std::size_t k = 0; k < arms; k++) {
    const double step = kTau * e.arms[k].frequency / static_cast<double>(samples);
    step_c[k] = std::cos(step);
    step_s[k] = std::sin(step);
  }
  out->reserve(out->size() + count);
  for (std::size_t i = 0; i < count; i++) {
    if (i % kExactEvery == 0) {
      const double t = static_cast<double>(i) / static_cast<double>(samples);
      for (std::size_t k = 0; k < arms; k++) {
        const double angle = kTau * (e.arms[k].frequency * t + e.arms[k].phase);
        c[k] = std::cos(angle);
        s[k] = std::sin(angle);
      }
    }
    Vec2 p;
    for (std::size_t k = 0; k < arms; k++) {
      p.x += e.arms[k].radius * c[k];
      p.y += e.arms[k].radius * s[k];
      const double next_c = c[k] * step_c[k] - s[k] * step_s[k];
      s[k] = s[k] * step_c[k] + c[k] * step_s[k];
      c[k] = next_c;
    }
    out->push_back(p);
  }
}
}  // namespace

Vec2 Position(const Epicycle& e, double t) {
  Vec2 p;
  for (const Arm& a : e.arms) {
    const double angle = kTau * (a.frequency * t + a.phase);
    p.x += a.radius * std::cos(angle);
    p.y += a.radius * std::sin(angle);
  }
  return p;
}

std::vector<Vec2> Trace(const Epicycle& e, std::size_t samples) {
  std::vector<Vec2> out;
  TraceInto(e, samples, samples, &out);
  return out;
}

std::vector<Vec2> Trace(const Epicycle& e, std::size_t samples, double t_end) {
  t_end = std::clamp(t_end, 0.0, 1.0);
  // The samples before the pen by the full Trace's own arithmetic, so they are its prefix exactly.
  std::size_t count = 0;
  while (count < samples && static_cast<double>(count) / static_cast<double>(samples) < t_end) {
    count++;
  }
  std::vector<Vec2> out;
  TraceInto(e, samples, count, &out);
  out.push_back(Position(e, t_end));
  return out;
}

std::vector<Vec2> Joints(const Epicycle& e, double t) {
  std::vector<Vec2> out;
  out.reserve(e.arms.size() + 1);
  Vec2 p;
  out.push_back(p);
  // Position's sum, keeping every partial sum: the same arithmetic, so back() equals it exactly.
  for (const Arm& a : e.arms) {
    const double angle = kTau * (a.frequency * t + a.phase);
    p.x += a.radius * std::cos(angle);
    p.y += a.radius * std::sin(angle);
    out.push_back(p);
  }
  return out;
}

int SymmetryOrder(const Epicycle& e) {
  int base = 0, order = 0;
  bool have_base = false;
  for (const Arm& a : e.arms) {
    if (a.radius == 0) continue;
    if (!have_base) {
      base = a.frequency;
      have_base = true;
    } else {
      order = std::gcd(order, std::abs(a.frequency - base));
    }
  }
  return order;
}

double Reach(const Epicycle& e) {
  double r = 0;
  for (const Arm& a : e.arms) r += std::abs(a.radius);
  return r;
}

std::optional<Epicycle> Parse(const std::string& spec) {
  Epicycle e;
  std::istringstream words(spec);
  std::string word;
  while (words >> word) {
    Arm a;
    const char* s = word.c_str();
    char* end = nullptr;
    a.radius = std::strtod(s, &end);
    if (end == s || *end != ':') return std::nullopt;
    s = end + 1;
    const long f = std::strtol(s, &end, 10);
    if (end == s || (*end != ':' && *end != '\0')) return std::nullopt;
    a.frequency = static_cast<int>(f);
    if (*end == ':') {
      s = end + 1;
      a.phase = std::strtod(s, &end);
      if (end == s || *end != '\0') return std::nullopt;
    }
    e.arms.push_back(a);
  }
  if (e.arms.empty()) return std::nullopt;
  return e;
}

std::string Format(const Epicycle& e) {
  std::string out;
  for (const Arm& a : e.arms) {
    if (!out.empty()) out += ' ';
    AppendNumber(out, a.radius);
    out += ':' + std::to_string(a.frequency);
    if (a.phase != 0) {
      out += ':';
      AppendNumber(out, a.phase);
    }
  }
  return out;
}

}  // namespace cm
