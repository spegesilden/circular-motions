// Command-line front end for cm/sphere.hpp: a p/q curve on a sphere, as an SVG preview and/or an
// OBJ polyline for a real 3D viewer (f3d, Blender).
//
//     cm_sphere --p 3 --q 7 [--tilt DEG] [--azimuth DEG] [--samples N] [--colour single|t|part] [--gpu]
//               [-o out.svg] [--obj out.obj]
//
// The preview is orthographic. --tilt is how far the camera sits above the equator, so the north
// pole leans toward the viewer: 0 looks at the equator edge on, 90 straight down the axis (then the
// drawing is the curve's Shadow, and matches cm_svg drawing that epicycle point for point).
// --azimuth turns the camera about the axis, from +x: the default -90 looks from -y, and it is what
// cm_view's saved previews carry, its camera's direction. The half
// of the curve behind the sphere is dimmed. --colour is cm_svg's, with a part being one pass from
// pole to pole (cm/colour.hpp); the OBJ has no colour. Writes the SVG to stdout when neither -o nor --obj is
// given. --gpu computes the points on the graphics card (cm/gpu.hpp, CUDA), once for both files,
// and fails rather than falling back when there is none. Both files are cm::io's (cm/io.hpp), so cm_view saves the same bytes.

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "cm/gpu.hpp"
#include "cm/io.hpp"
#include "cm/sphere.hpp"

namespace {

void Usage() {
  std::fprintf(stderr,
               "usage: cm_sphere --p P --q Q [--tilt DEG] [--azimuth DEG] [--samples N] [--colour C] [--gpu]\n"
               "                 [-o FILE.svg] [--obj FILE.obj]\n"
               "P: pole-to-pole passes (whole, not 0), Q: windings around the axis (whole)\n"
               "--tilt: camera above the equator, 0 edge on .. 90 from above the north pole\n"
               "--azimuth: camera around the axis from +x, -90 (the default) looks from -y\n"
               "example: cm_sphere --p 3 --q 7 -o sphere.svg --obj sphere.obj\n"
               "--colour: single, t (hue along the curve) or part (a hue per pole-to-pole pass)\n"
               "--gpu: compute the points on the graphics card (CUDA)\n"
               "defaults: --p 1 --q 12 --tilt 30 --azimuth -90 --samples 4000 --colour single\n");
}

}  // namespace

int main(int argc, char** argv) {
  std::string svg, obj;
  cm::SphereCurve curve{1, 12, 1};
  long samples = 4000;
  double tilt = 30, azimuth = -90;
  bool gpu = false;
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
    else if (a == "--azimuth") azimuth = std::atof(value());
    else if (a == "--samples") samples = std::atol(value());
    else if (a == "--gpu") gpu = true;
    else if (a == "--colour") {
      if (!cm::io::ParseColouring(value(), &colouring)) {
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
  const auto n = static_cast<std::size_t>(samples);
  // Each file is written in full or not at all, the OBJ first, as before.
  const auto write = [](const std::string& path, const std::string& text) {
    std::string error;
    if (cm::io::WriteFile(path, text, cm::io::Overwrite::kAllow, &error) == cm::io::Written::kOk)
      return true;
    std::fprintf(stderr, "%s\n", error.c_str());
    return false;
  };
  // One trace for both files: the CPU's, or with --gpu the card's.
  std::vector<cm::Vec3> points;
  if (gpu) {
    std::string error;
    if (!cm::gpu::Trace(curve, n, &points, &error)) {
      std::fprintf(stderr, "%s\n", error.c_str());
      return 1;
    }
  } else {
    points = cm::Trace(curve, n);
  }
  if (!obj.empty() && !write(obj, cm::io::Obj(curve, points))) return 1;
  if (!svg.empty() || obj.empty()) {
    cm::io::SphereSvg settings;
    settings.samples = n;
    settings.tilt = tilt;
    settings.azimuth = azimuth;
    settings.colouring = colouring;
    const std::string text = cm::io::Svg(curve, points, settings);
    if (svg.empty())
      std::fwrite(text.data(), 1, text.size(), stdout);
    else if (!write(svg, text))
      return 1;
  }
  return 0;
}
