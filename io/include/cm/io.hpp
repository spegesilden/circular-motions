#pragma once

// The figures as files: an epicycle as SVG, a sphere curve as an SVG preview or an OBJ polyline.
// This is where cm_svg, cm_sphere and cm_view write from, so a file saved in the viewer has the
// same bytes as the tool's for the same figure and settings.
//
// A library of its own, as torus-viewer's io/, because core/ does no I/O (CLAUDE.md, "The one
// structural rule"). The writers build text and do not touch the disk; WriteFile is the one place
// a file is opened. It depends on core/ and nothing else, and is built only beside the tools and
// tests, so a parent project still gets cm::core alone.

#include <cstddef>
#include <string>
#include <vector>

#include "cm/colour.hpp"
#include "cm/epicycle.hpp"
#include "cm/sphere.hpp"

namespace cm::io {

/// cm_svg's settings, with its defaults.
struct FlatSvg {
  std::size_t samples = 4000;
  double size = 800;    ///< the square canvas, in px; the reach circle fills 95% of it
  double stroke = 1;    ///< line width, in px
  bool light = false;   ///< dark line on white, for print, instead of light on black
  Colouring colouring = Colouring::kSingle;
};

/// cm_sphere's settings, with its defaults. The view is orthographic, on an 800 px canvas.
struct SphereSvg {
  std::size_t samples = 4000;
  double tilt = 30;      ///< degrees the camera sits above the equator: 0 edge on, 90 from the pole
  double azimuth = -90;  ///< degrees about the axis from +x to the camera; -90 is cm_sphere's, on -y
  Colouring colouring = Colouring::kSingle;
};

/// The epicycle as an SVG document. Positive frequencies turn counter-clockwise on the page.
/// Reach(e) must be positive.
std::string Svg(const Epicycle& e, const FlatSvg& settings = {});

/// The same, drawn from a trace already made: `points` as Trace(e, n) gives it (or cm::gpu's
/// Trace, cm/gpu.hpp), and settings.samples unused -- the number of points is the sample count.
std::string Svg(const Epicycle& e, const std::vector<Vec2>& points, const FlatSvg& settings = {});

/// The sphere curve as an SVG preview: the back half dimmed, then the sphere's outline, then the
/// front. At tilt 90 it is the curve's Shadow, point for point as Svg(Shadow(c)) draws it.
std::string Svg(const SphereCurve& c, const SphereSvg& settings = {});
std::string Svg(const SphereCurve& c, const std::vector<Vec3>& points,
                const SphereSvg& settings = {});  ///< from a trace already made, as the flat one

/// The sphere curve as an OBJ: `samples` vertices and one closed polyline through them, z up.
std::string Obj(const SphereCurve& c, std::size_t samples = 4000);
std::string Obj(const SphereCurve& c, const std::vector<Vec3>& points);  ///< from a trace made

/// --colour's values: "single", "t" (the hue along t), "part" (a hue per lobe or pass).
bool ParseColouring(const std::string& name, Colouring* out);

/// Whether WriteFile may replace a file already at the path.
enum class Overwrite {
  kRefuse,  ///< an existing path is left as it was, and the result is kExists
  kAllow,   ///< replace it: what the tools' -o has always done
};

enum class Written { kOk, kExists, kFailed };

/// Writes `text` to `path`. On anything but kOk, `*error` (when given) says why, as perror would:
/// "path: reason".
Written WriteFile(const std::string& path, const std::string& text, Overwrite overwrite,
                  std::string* error = nullptr);

}  // namespace cm::io
