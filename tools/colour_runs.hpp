#pragma once

// What cm_svg and cm_sphere share to write a coloured line as SVG, which gives a path one stroke:
// the closed trace cut into runs of segments of one colour, each its own path. Header-only, for the
// tools; core/ says which hue a point gets (cm/colour.hpp) and nothing about SVG.

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <string>
#include <vector>

#include "cm/colour.hpp"

namespace cm::tools {

/// Segments first .. last - 1, where segment i runs from point i to point i + 1 (wrapping to 0).
struct Run {
  std::size_t first = 0, last = 0;
  Rgb colour;
};

/// The n segments of a trace of n points, in runs of one colour. kSingle is one run, coloured
/// `single`. kAlongT changes every whole degree of hue, 360 runs, too fine to see as steps.
inline std::vector<Run> ColourRuns(Colouring colouring, int parts, std::size_t n, Rgb single) {
  if (colouring == Colouring::kSingle || n == 0) return {{0, n, single}};
  std::vector<Run> runs;
  double key = 0;
  for (std::size_t i = 0; i < n; i++) {
    const double t = (i + 0.5) / n;  // the segment's middle
    const double hue = HueAt(colouring, t, parts);
    const double k = colouring == Colouring::kAlongT ? std::floor(hue) : hue;
    if (runs.empty() || k != key) {
      // Along t, the colour at the middle of this run's degree of hue (200 + 360 t, solved for t).
      const double at = colouring == Colouring::kAlongT ? (k + 0.5 - 200) / 360 : t;
      runs.push_back({i, i, ColourAt(colouring, at, parts)});
      key = k;
    }
    runs.back().last = i + 1;
  }
  return runs;
}

inline std::string Hex(Rgb c) {
  const auto byte = [](double v) {
    return static_cast<int>(std::lround(std::fmin(1.0, std::fmax(0.0, v)) * 255));
  };
  char buf[8];
  std::snprintf(buf, sizeof buf, "#%02x%02x%02x", byte(c.r), byte(c.g), byte(c.b));
  return buf;
}

/// --colour's values: single, t (hue along t), part (a hue per lobe or pass).
inline bool ParseColouring(const std::string& s, Colouring* out) {
  if (s == "single") *out = Colouring::kSingle;
  else if (s == "t") *out = Colouring::kAlongT;
  else if (s == "part") *out = Colouring::kPerPart;
  else return false;
  return true;
}

}  // namespace cm::tools
