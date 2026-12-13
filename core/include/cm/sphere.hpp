#pragma once

#include <cstddef>
#include <vector>

#include "cm/epicycle.hpp"

// Curves on a sphere (Clelia curves): the point moves down from the north pole at one whole-number
// rate and around the axis at another, so the curve closes at t = 1.
//
//   theta = 2 pi p t   (polar angle, down from the north pole)
//   phi   = 2 pi q t   (longitude, around the axis)
//   P     = R (sin theta cos phi, sin theta sin phi, cos theta)
//
// The sphere is centred on the origin with the north pole on +z. Projection, camera and depth are
// the viewer's business, not this library's.

namespace cm {

struct Vec3 {
  double x = 0, y = 0, z = 0;
};

struct SphereCurve {
  int p = 1;          // pole-to-pole passes: north to south and back, p times
  int q = 1;          // windings around the axis
  double radius = 1;  // radius of the sphere
};

// Where the point is at time t. The curve closes over t in [0, 1).
Vec3 Position(const SphereCurve& c, double t);

// `samples` points evenly spaced over one period, t = i / samples, closing point not repeated, by
// rotation of theta and phi with Position's own every kExactEvery samples (as the epicycle Trace).
std::vector<Vec3> Trace(const SphereCurve& c, std::size_t samples);

// The curve so far, from the north pole down to the point at `t_end` (clamped to [0, 1]): a
// prefix of Trace(c, samples), then Position(c, t_end), as the epicycle's partial Trace.
std::vector<Vec3> Trace(const SphereCurve& c, std::size_t samples, double t_end);

// The curve seen from above the pole (its x and y, dropping z) as an epicycle: two arms of radius
// R/2, frequencies q + p (phase -1/4) and q - p (phase +1/4). Every two-arm rose with equal radii
// is the shadow of a sphere curve, which is how the flat figures and the sphere connect.
Epicycle Shadow(const SphereCurve& c);

}  // namespace cm
