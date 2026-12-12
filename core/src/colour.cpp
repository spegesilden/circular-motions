#include "cm/colour.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace cm {

namespace {

constexpr double kFirstHue = 200;  // ks's hue(0): a light blue
constexpr double kHueStep = 47;    // ks's step per generation, so neighbours never look alike
constexpr double kSaturation = 0.75, kLightness = 0.62;

}  // namespace

Rgb Hsl(double hue, double saturation, double lightness) {
  const double h = std::fmod(std::fmod(hue, 360) + 360, 360);
  const auto f = [&](double n) {
    const double k = std::fmod(n + h / 30, 12);
    const double amount = saturation * std::min(lightness, 1 - lightness);
    return lightness - amount * std::max(-1.0, std::min({k - 3, 9 - k, 1.0}));
  };
  return {f(0), f(8), f(4)};
}

int Parts(const Epicycle& e) { return std::max(1, SymmetryOrder(e)); }

int Parts(const SphereCurve& c) { return std::max(1, 2 * std::abs(c.p)); }

double HueAt(Colouring colouring, double t, int parts) {
  t -= std::floor(t);
  switch (colouring) {
    case Colouring::kSingle: return 0;
    case Colouring::kAlongT: return kFirstHue + 360 * t;
    case Colouring::kPerPart: {
      const int n = std::max(1, parts);
      // floor(t n) is n for t just under 1 only through rounding; that is still the last part.
      const int k = std::min(n - 1, static_cast<int>(std::floor(t * n)));
      return kFirstHue + kHueStep * k;
    }
  }
  return 0;
}

Rgb ColourAt(Colouring colouring, double t, int parts) {
  return Hsl(HueAt(colouring, t, parts), kSaturation, kLightness);
}

}  // namespace cm
