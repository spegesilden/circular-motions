// The SVG writers, moved here from cm_svg and cm_sphere unchanged in what they write.

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <string>
#include <vector>

#include "cm/io.hpp"
#include "colour_runs.hpp"

namespace cm::io {
namespace {

constexpr double kDegree = 3.14159265358979323846 / 180;

/// printf onto the end of `out`.
#if defined(__GNUC__)
__attribute__((format(printf, 2, 3)))
#endif
void Append(std::string& out, const char* format, ...) {
  char buf[256];
  va_list args;
  va_start(args, format);
  const int n = std::vsnprintf(buf, sizeof buf, format, args);
  va_end(args);
  if (n < 0) return;
  if (static_cast<std::size_t>(n) < sizeof buf) {
    out.append(buf, static_cast<std::size_t>(n));
    return;
  }
  std::string big(static_cast<std::size_t>(n) + 1, '\0');
  va_start(args, format);
  std::vsnprintf(big.data(), big.size(), format, args);
  va_end(args);
  out.append(big.data(), static_cast<std::size_t>(n));
}

/// cos and sin of an angle in degrees, exact at the quarter turns, so cm_sphere's camera on -y
/// gives the screen axes exactly x and z and the same bytes it wrote before the azimuth existed.
void CosSin(double degrees, double* c, double* s) {
  const double quarters = degrees / 90;
  if (quarters == std::round(quarters)) {
    const long k = ((static_cast<long>(quarters) % 4) + 4) % 4;
    const double cs[4] = {1, 0, -1, 0}, sn[4] = {0, 1, 0, -1};
    *c = cs[k], *s = sn[k];
    return;
  }
  *c = std::cos(degrees * kDegree), *s = std::sin(degrees * kDegree);
}

double Dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

/// The SVG path data of the segments i -> i+1 (wrapping), for i in [first, last), whose midpoint
/// is on the wanted side of the sphere: a run of such segments is one subpath.
std::string Subpaths(const std::vector<Vec3>& pts, const std::vector<double>& sx,
                     const std::vector<double>& sy, Vec3 eye, bool front, std::size_t first,
                     std::size_t last) {
  std::string d;
  bool open = false;
  const std::size_t n = pts.size();
  for (std::size_t i = first; i < last; i++) {
    const std::size_t j = (i + 1) % n;
    const Vec3 mid{(pts[i].x + pts[j].x) / 2, (pts[i].y + pts[j].y) / 2,
                   (pts[i].z + pts[j].z) / 2};
    if ((Dot(mid, eye) >= 0) != front) {
      open = false;
      continue;
    }
    if (!open) {
      Append(d, "%sM%.2f %.2f", d.empty() ? "" : " ", sx[i], sy[i]);
      open = true;
    }
    Append(d, " L%.2f %.2f", sx[j], sy[j]);
  }
  return d;
}

}  // namespace

std::string Svg(const Epicycle& e, const FlatSvg& s) { return Svg(e, Trace(e, s.samples), s); }

std::string Svg(const Epicycle& e, const std::vector<Vec2>& pts, const FlatSvg& s) {
  std::string out;
  // Fit the reach circle inside the canvas with a 5% margin; SVG's y axis points down, so flip it
  // to keep positive frequencies turning counter-clockwise on screen.
  const double half = s.size / 2, scale = half * 0.95 / Reach(e);
  const char* bg = s.light ? "#ffffff" : "#000000";
  const char* fg = s.light ? "#111111" : "#f2f2f2";
  Append(out,
         "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"%g\" height=\"%g\" "
         "viewBox=\"0 0 %g %g\">\n<rect width=\"100%%\" height=\"100%%\" fill=\"%s\"/>\n",
         s.size, s.size, s.size, s.size, bg);
  const auto point = [&](std::size_t i, bool first) {
    Append(out, "%s%.2f %.2f", first ? "M" : " L", half + pts[i].x * scale,
           half - pts[i].y * scale);
  };
  if (s.colouring == Colouring::kSingle) {
    // One closed path, as before colour existed: the same bytes for the same spec.
    Append(out,
           "<path fill=\"none\" stroke=\"%s\" stroke-width=\"%g\" stroke-linejoin=\"round\" "
           "d=\"",
           fg, s.stroke);
    for (std::size_t i = 0; i < pts.size(); i++) point(i, i == 0);
    out += " Z\"/>\n</svg>\n";
    return out;
  }
  // A path per run of one colour. Round caps hide the joins between runs. The palette is for a
  // dark ground; on light it is the same hues, which still read on white.
  Append(out,
         "<g fill=\"none\" stroke-width=\"%g\" stroke-linejoin=\"round\" "
         "stroke-linecap=\"round\">\n",
         s.stroke);
  for (const auto& run : ColourRuns(s.colouring, Parts(e), pts.size(), Rgb{})) {
    Append(out, "<path stroke=\"%s\" d=\"", Hex(run.colour).c_str());
    for (std::size_t i = run.first; i <= run.last; i++) point(i % pts.size(), i == run.first);
    out += "\"/>\n";
  }
  out += "</g>\n</svg>\n";
  return out;
}

std::string Svg(const SphereCurve& c, const SphereSvg& s) { return Svg(c, Trace(c, s.samples), s); }

std::string Svg(const SphereCurve& c, const std::vector<Vec3>& pts, const SphereSvg& s) {
  // The camera at `azimuth` about the axis, raised by the tilt; z is up. At tilt 90 from -y the
  // screen axes are x and y, the same as the flat Svg's.
  double ce, se, ca, sa;
  CosSin(s.tilt, &ce, &se);
  CosSin(s.azimuth, &ca, &sa);
  const Vec3 eye{ce * ca, ce * sa, se};
  const Vec3 right{-sa, ca, 0};
  const Vec3 up{-se * ca, -se * sa, ce};
  // The flat Svg's canvas: 800 px, the sphere's outline 5% in from the edge, y flipped.
  const double size = 800, half = size / 2, scale = half * 0.95 / c.radius;
  std::vector<double> sx, sy;
  sx.reserve(pts.size());
  sy.reserve(pts.size());
  for (const Vec3& v : pts) {
    sx.push_back(half + Dot(v, right) * scale);
    sy.push_back(half - Dot(v, up) * scale);
  }

  std::string out;
  Append(out,
         "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"%g\" height=\"%g\" "
         "viewBox=\"0 0 %g %g\">\n<rect width=\"100%%\" height=\"100%%\" fill=\"#000000\"/>\n"
         "<g fill=\"none\" stroke-linejoin=\"round\" stroke-linecap=\"round\">\n",
         size, size, size, size);
  // Far to near: the back of the curve, the sphere's outline, the front. A path per run of one
  // colour (one run, #f2f2f2, for kSingle), and within it a subpath per stretch on one side.
  const auto runs = ColourRuns(s.colouring, Parts(c), pts.size(), {0.95, 0.95, 0.95});
  const auto paths = [&](bool front, const char* extra) {
    for (const auto& run : runs) {
      const std::string d = Subpaths(pts, sx, sy, eye, front, run.first, run.last);
      if (runs.size() > 1 && d.empty()) continue;  // this run is all on the other side
      Append(out, "<path stroke=\"%s\"%s stroke-width=\"1\" d=\"", Hex(run.colour).c_str(), extra);
      out += d;
      out += "\"/>\n";
    }
  };
  paths(false, " stroke-opacity=\"0.25\"");
  Append(out,
         "<circle cx=\"%g\" cy=\"%g\" r=\"%g\" stroke=\"#f2f2f2\" stroke-opacity=\"0.15\" "
         "stroke-width=\"1\"/>\n",
         half, half, c.radius * scale);
  paths(true, "");
  out += "</g>\n</svg>\n";
  return out;
}

bool ParseColouring(const std::string& name, Colouring* out) {
  if (name == "single") *out = Colouring::kSingle;
  else if (name == "t") *out = Colouring::kAlongT;
  else if (name == "part") *out = Colouring::kPerPart;
  else return false;
  return true;
}

}  // namespace cm::io
