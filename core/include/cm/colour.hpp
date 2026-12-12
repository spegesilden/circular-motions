#pragma once

#include "cm/epicycle.hpp"
#include "cm/sphere.hpp"

// Colour along a figure. Pure arithmetic on t, like the rest of core/: it says which hue a point
// gets, and drawing it is the tools' business. The hues are koch-sierpinski's, hsl(200 + 47 k,
// 75%, 62%) for part k (its "colour by step"), so a figure here sits beside one of its figures in
// the same palette -- and a parent project (torus-viewer) colours a cm figure the way cm_view does
// by calling the same functions.

namespace cm {

struct Rgb {
  double r = 0, g = 0, b = 0;  // each in [0, 1]
};

// CSS Color 4's hsl-to-rgb: hue in degrees (any value, wrapped), saturation and lightness in
// [0, 1]. The same as torus-viewer's Hsl in app/figure.cpp, which is what the browser's hsl()
// strings in koch-sierpinski meant.
Rgb Hsl(double hue, double saturation, double lightness);

enum class Colouring {
  kSingle,   // one colour, the tool's own (cm_svg's #f2f2f2)
  kAlongT,   // the hue turns once around the wheel from t = 0 to 1, so the seam does not show
  kPerPart,  // one ks hue per part: a lobe of the flat figure, a pole-to-pole pass on the sphere
};

// How many parts kPerPart colours. A flat figure: its symmetry order, since t in [k/n, (k+1)/n)
// is one copy of the repeating lobe (1 for a circle). A sphere curve: 2|p| -- t in [k/2p,
// (k+1)/2p) runs from one pole to the other.
int Parts(const Epicycle& e);
int Parts(const SphereCurve& c);

// The hue, in degrees, at time t (taken mod 1) under `colouring`, with the figure in `parts`
// parts. kAlongT is 200 + 360 t; kPerPart is 200 + 47 k for the part k that t falls in. kSingle
// has no hue and gives 0 -- the caller draws its own colour.
double HueAt(Colouring colouring, double t, int parts);

// The colour at t: HueAt at ks's saturation and lightness (75%, 62%), suited to a dark ground.
Rgb ColourAt(Colouring colouring, double t, int parts);

}  // namespace cm
