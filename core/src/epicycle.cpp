#include "cm/epicycle.hpp"

#include <cmath>
#include <cstdlib>
#include <numeric>
#include <sstream>

namespace cm {

namespace {
constexpr double kTau = 6.28318530717958647692;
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
  out.reserve(samples);
  for (std::size_t i = 0; i < samples; i++) {
    out.push_back(Position(e, static_cast<double>(i) / static_cast<double>(samples)));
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

}  // namespace cm
