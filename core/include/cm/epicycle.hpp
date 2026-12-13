#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

// Epicycles: a chain of arms, each a circle riding on the rim of the one before it. The pen sits at
// the end of the last arm. With whole-number frequencies the pen returns to its start at t = 1, so
// every figure is a closed curve.

namespace cm {

struct Vec2 {
  double x = 0, y = 0;
};

struct Arm {
  double radius = 1;  // length of this arm
  int frequency = 1;  // turns per unit time; negative turns clockwise
  double phase = 0;   // starting angle, in turns (0.25 = a quarter turn)
};

struct Epicycle {
  std::vector<Arm> arms;
};

// Where the pen is at time t. The figure closes over t in [0, 1).
Vec2 Position(const Epicycle& e, double t);

// How often a Trace takes Position's own cos and sin again: every sample with i a multiple of this
// is Position(e, i / samples) exactly. Between them each arm is rotated on from the last sample by
// its fixed step, which is about eight times faster and within about 1e-14 of the reach.
inline constexpr std::size_t kExactEvery = 64;

// `samples` points evenly spaced over one period, t = i / samples, by rotation (kExactEvery). The
// closing point (t = 1) is not repeated; a renderer closes the path itself.
std::vector<Vec2> Trace(const Epicycle& e, std::size_t samples);

// The curve drawn so far, from t = 0 up to the pen at `t_end` (clamped to [0, 1]): the points of
// Trace(e, samples) with t = i / samples < t_end, the same numbers exactly, then Position(e, t_end)
// itself, so the line ends at the pen. A prefix of the full trace plus one point; at t_end = 1
// that point is the closing one, so this one is drawn as an open strip.
std::vector<Vec2> Trace(const Epicycle& e, std::size_t samples, double t_end);

// The machinery at time t: the centre, then the tip of every arm in turn, arms.size() + 1 points.
// Joint k + 1 is |radius| from joint k, and the last joint is Position(e, t).
std::vector<Vec2> Joints(const Epicycle& e, double t);

// Order of rotational symmetry: the largest k such that turning the figure by 1/k of a full turn
// maps it onto itself. It is the gcd of the differences between the arms' frequencies (arms of
// zero radius ignored); 0 means every arm turns at the same rate, a circle, symmetric at any angle.
int SymmetryOrder(const Epicycle& e);

// Largest distance the pen can reach from the centre: the sum of the radii.
double Reach(const Epicycle& e);

// Parses "R:F[:P] R:F[:P] ..." -- radius, frequency, optional phase in turns, space separated.
// Example: "1:1 0.5:-7 0.25:17". Returns nothing on malformed input.
std::optional<Epicycle> Parse(const std::string& spec);

// The spec Parse reads back to the same arms, exactly: "R:F" per arm, ":P" added when the phase is
// not 0, each number in the fewest digits that still round-trip.
std::string Format(const Epicycle& e);

}  // namespace cm
