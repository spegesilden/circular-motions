// Command-line front end for cm/sphere.hpp: a p/q curve on a sphere, as an SVG preview and/or an
// OBJ polyline for a real 3D viewer (f3d, Blender).
//
//     cm_sphere --p 3 --q 7 [--tilt DEG] [--samples N] [--colour single|t|part] [-o out.svg]
//               [--obj out.obj]
//
// The preview is orthographic. --tilt is how far the camera sits above the equator, so the north
// pole leans toward the viewer: 0 looks at the equator edge on, 90 straight down the axis (then the
// drawing is the curve's Shadow, and matches cm_svg drawing that epicycle point for point). The half
// of the curve behind the sphere is dimmed. --colour is cm_svg's, with a part being one pass from
// pole to pole (cm/colour.hpp); the OBJ has no colour. Writes the SVG to stdout when neither -o nor --obj is
// given.

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "cm/sphere.hpp"
#include "colour_runs.hpp"

namespace {

constexpr double kDegree = 3.14159265358979323846 / 180;

void Usage() {
  std::fprintf(stderr,
               "usage: cm_sphere --p P --q Q [--tilt DEG] [--samples N] [--colour C] [-o FILE.svg]\n"
               "                 [--obj FILE.obj]\n"
               "P: pole-to-pole passes (whole, not 0), Q: windings around the axis (whole)\n"
               "--tilt: camera above the equator, 0 edge on .. 90 from above the north pole\n"
               "example: cm_sphere --p 3 --q 7 -o sphere.svg --obj sphere.obj\n"
               "--colour: single, t (hue along the curve) or part (a hue per pole-to-pole pass)\n"
               "defaults: --p 1 --q 12 --tilt 30 --samples 4000 --colour single\n");
}

double Dot(cm::Vec3 a, cm::Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

// One SVG path of the segments i -> i+1 (wrapping), for i in [first, last), whose midpoint is on
// the wanted side of the sphere: a run of such segments is one subpath.
std::string Subpaths(const std::vector<cm::Vec3>& pts, const std::vector<double>& sx,
                     const std::vector<double>& sy, cm::Vec3 eye, bool front, std::size_t first,
                     std::size_t last) {
  std::string d;
  char buf[64];
  bool open = false;
  const std::size_t n = pts.size();
  for (std::size_t i = first; i < last; i++) {
    const std::size_t j = (i + 1) % n;
    const cm::Vec3 mid{(pts[i].x + pts[j].x) / 2, (pts[i].y + pts[j].y) / 2,
                       (pts[i].z + pts[j].z) / 2};
    if ((Dot(mid, eye) >= 0) != front) {
      open = false;
      continue;
    }
    if (!open) {
      std::snprintf(buf, sizeof buf, "%sM%.2f %.2f", d.empty() ? "" : " ", sx[i], sy[i]);
      d += buf;
      open = true;
    }
    std::snprintf(buf, sizeof buf, " L%.2f %.2f", sx[j], sy[j]);
    d += buf;
  }
  return d;
}

}  // namespace

int main(int argc, char** argv) {
  std::string svg, obj;
  cm::SphereCurve curve{1, 12, 1};
  long samples = 4000;
  double tilt = 30;
  cm::Colouring colouring = cm::Colouring::kSingle;
  for (int i = 1; i < argc; i++) {
    const std::string a = argv[i];
    const auto value = [&]() -> const char* {
      if (i + 1 >= argc) {
        std::fprintf(stderr, "%s needs a value\n", a.c_str());
        std::exit(2);
      }
      return argv[++i];
    };
    if (a == "--p") curve.p = std::atoi(value());
    else if (a == "--q") curve.q = std::atoi(value());
    else if (a == "--tilt") tilt = std::atof(value());
    else if (a == "--samples") samples = std::atol(value());
    else if (a == "--colour") {
      if (!cm::tools::ParseColouring(value(), &colouring)) {
        Usage();
        return 2;
      }
    } else if (a == "-o") svg = value();
    else if (a == "--obj") obj = value();
    else {
      Usage();
      return a == "-h" || a == "--help" ? 0 : 2;
    }
  }
  if (curve.p == 0 || samples < 3 || tilt < -90 || tilt > 90) {
    std::fprintf(stderr, "need --p not 0, --samples >= 3, -90 <= --tilt <= 90\n");
    return 2;
  }
  const auto pts = cm::Trace(curve, static_cast<std::size_t>(samples));

  if (!obj.empty()) {
    FILE* fp = std::fopen(obj.c_str(), "w");
    if (!fp) {
      std::perror(obj.c_str());
      return 1;
    }
    std::fprintf(fp, "# cm_sphere: p = %d, q = %d, R = %g, %ld samples; z is up\no curve\n",
                 curve.p, curve.q, curve.radius, samples);
    for (const cm::Vec3& v : pts) std::fprintf(fp, "v %.9g %.9g %.9g\n", v.x, v.y, v.z);
    std::fprintf(fp, "l");
    for (long k = 1; k <= samples; k++) std::fprintf(fp, " %ld", k);
    std::fprintf(fp, " 1\n");
    std::fclose(fp);
  }

  if (!svg.empty() || obj.empty()) {
    // Camera on the -y side, raised by the tilt; z is up. At 90 the screen axes are x and y, the
    // same as cm_svg's.
    const double el = tilt * kDegree;
    const cm::Vec3 eye{0, -std::cos(el), std::sin(el)};
    const cm::Vec3 right{1, 0, 0};
    const cm::Vec3 up{0, std::sin(el), std::cos(el)};
    // The same canvas as cm_svg: 800 px, the sphere's outline 5% in from the edge, y flipped.
    const double size = 800, half = size / 2, scale = half * 0.95 / curve.radius;
    std::vector<double> sx, sy;
    sx.reserve(pts.size());
    sy.reserve(pts.size());
    for (const cm::Vec3& v : pts) {
      sx.push_back(half + Dot(v, right) * scale);
      sy.push_back(half - Dot(v, up) * scale);
    }

    FILE* fp = svg.empty() ? stdout : std::fopen(svg.c_str(), "w");
    if (!fp) {
      std::perror(svg.c_str());
      return 1;
    }
    std::fprintf(fp,
                 "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"%g\" height=\"%g\" "
                 "viewBox=\"0 0 %g %g\">\n<rect width=\"100%%\" height=\"100%%\" fill=\"#000000\"/>\n"
                 "<g fill=\"none\" stroke-linejoin=\"round\" stroke-linecap=\"round\">\n",
                 size, size, size, size);
    // far to near: the back of the curve, the sphere's outline, the front. A path per run of one
    // colour (one run, #f2f2f2, without --colour), and within it a subpath per stretch on one side.
    const auto runs =
        cm::tools::ColourRuns(colouring, cm::Parts(curve), pts.size(), {0.95, 0.95, 0.95});
    const auto paths = [&](bool front, const char* extra) {
      for (const auto& run : runs) {
        const std::string d = Subpaths(pts, sx, sy, eye, front, run.first, run.last);
        if (runs.size() > 1 && d.empty()) continue;  // this run is all on the other side
        std::fprintf(fp, "<path stroke=\"%s\"%s stroke-width=\"1\" d=\"%s\"/>\n",
                     cm::tools::Hex(run.colour).c_str(), extra, d.c_str());
      }
    };
    paths(false, " stroke-opacity=\"0.25\"");
    std::fprintf(fp, "<circle cx=\"%g\" cy=\"%g\" r=\"%g\" stroke=\"#f2f2f2\" stroke-opacity=\"0.15\" "
                 "stroke-width=\"1\"/>\n", half, half, curve.radius * scale);
    paths(true, "");
    std::fprintf(fp, "</g>\n</svg>\n");
    if (fp != stdout) std::fclose(fp);
  }
  return 0;
}
