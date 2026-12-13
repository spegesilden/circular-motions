// Command-line front end: trace an epicycle and write it as SVG.
//
//     cm_svg [--samples N] [--size PX] [--stroke W] [--light] [--colour single|t|part] [--gpu]
//            [-o out.svg] "R:F[:P] R:F[:P] ..."
//
// Each R:F[:P] is one arm: radius, whole-number frequency (turns per period, negative is
// clockwise), optional starting phase in turns. Light line on black by default (--light for dark
// on white, for print). --colour t turns the hue once around the curve, --colour part gives each
// lobe of the symmetry its own hue (cm/colour.hpp, koch-sierpinski's palette); single is one colour
// and the default. --gpu computes the points on the graphics card (cm/gpu.hpp, CUDA) and fails,
// rather than falling back, when there is none. Writes to stdout without -o. The SVG itself is cm::io::Svg's, so cm_view saves
// the same bytes.

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "cm/epicycle.hpp"
#include "cm/gpu.hpp"
#include "cm/io.hpp"

namespace {

void Usage() {
  std::fprintf(stderr,
               "usage: cm_svg [--samples N] [--size PX] [--stroke W] [--light] [--colour C] [--gpu]\n"
               "              [-o FILE] SPEC\n"
               "SPEC: \"R:F[:P] ...\" radius, integer frequency, optional phase in turns\n"
               "example: cm_svg -o rose.svg \"1:1 0.5:-7 0.25:17\"\n"
               "--colour: single, t (hue along the curve) or part (a hue per lobe)\n"
               "--gpu: compute the points on the graphics card (CUDA)\n"
               "defaults: --samples 4000 --size 800 --stroke 1 --colour single\n");
}

}  // namespace

int main(int argc, char** argv) {
  std::string spec, out;
  long samples = 4000;
  double size = 800, stroke = 1;
  bool light = false, gpu = false;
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
    if (a == "--samples") samples = std::atol(value());
    else if (a == "--size") size = std::atof(value());
    else if (a == "--stroke") stroke = std::atof(value());
    else if (a == "--light") light = true;
    else if (a == "--gpu") gpu = true;
    else if (a == "--colour") {
      if (!cm::io::ParseColouring(value(), &colouring)) {
        Usage();
        return 2;
      }
    } else if (a == "-o") out = value();
    else if (a == "-h" || a == "--help") { Usage(); return 0; }
    else if (!a.empty() && a[0] == '-' && !(a.size() > 1 && (std::isdigit(a[1]) || a[1] == '.'))) {
      std::fprintf(stderr, "unknown option %s\n", a.c_str());
      Usage();
      return 2;
    } else {
      if (!spec.empty()) spec += ' ';
      spec += a;
    }
  }
  const auto e = cm::Parse(spec);
  if (!e || samples < 3 || size <= 0) {
    Usage();
    return 2;
  }
  const double reach = cm::Reach(*e);
  if (reach <= 0) {
    std::fprintf(stderr, "every arm has zero radius\n");
    return 2;
  }

  cm::io::FlatSvg settings;
  settings.samples = static_cast<std::size_t>(samples);
  settings.size = size;
  settings.stroke = stroke;
  settings.light = light;
  settings.colouring = colouring;
  std::string svg;
  if (gpu) {
    std::vector<cm::Vec2> points;
    std::string error;
    if (!cm::gpu::Trace(*e, settings.samples, &points, &error)) {
      std::fprintf(stderr, "%s\n", error.c_str());
      return 1;
    }
    svg = cm::io::Svg(*e, points, settings);
  } else {
    svg = cm::io::Svg(*e, settings);
  }
  if (out.empty()) {
    std::fwrite(svg.data(), 1, svg.size(), stdout);
    return 0;
  }
  std::string error;
  if (cm::io::WriteFile(out, svg, cm::io::Overwrite::kAllow, &error) != cm::io::Written::kOk) {
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
  }
  return 0;
}
