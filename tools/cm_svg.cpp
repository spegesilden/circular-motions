// Command-line front end: trace an epicycle and write it as SVG.
//
//     cm_svg [--samples N] [--size PX] [--stroke W] [--light] [-o out.svg] "R:F[:P] R:F[:P] ..."
//
// Each R:F[:P] is one arm: radius, whole-number frequency (turns per period, negative is
// clockwise), optional starting phase in turns. Light line on black by default (--light for dark
// on white, for print). Writes to stdout without -o.

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "cm/epicycle.hpp"

namespace {

void Usage() {
  std::fprintf(stderr,
               "usage: cm_svg [--samples N] [--size PX] [--stroke W] [--light] [-o FILE] SPEC\n"
               "SPEC: \"R:F[:P] ...\" radius, integer frequency, optional phase in turns\n"
               "example: cm_svg -o rose.svg \"1:1 0.5:-7 0.25:17\"\n"
               "defaults: --samples 4000 --size 800 --stroke 1\n");
}

}  // namespace

int main(int argc, char** argv) {
  std::string spec, out;
  long samples = 4000;
  double size = 800, stroke = 1;
  bool light = false;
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
    else if (a == "-o") out = value();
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

  FILE* f = out.empty() ? stdout : std::fopen(out.c_str(), "w");
  if (!f) {
    std::perror(out.c_str());
    return 1;
  }
  // Fit the reach circle inside the canvas with a 5% margin; SVG's y axis points down, so flip it
  // to keep positive frequencies turning counter-clockwise on screen.
  const double half = size / 2, scale = half * 0.95 / reach;
  const char* bg = light ? "#ffffff" : "#000000";
  const char* fg = light ? "#111111" : "#f2f2f2";
  std::fprintf(f,
               "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"%g\" height=\"%g\" "
               "viewBox=\"0 0 %g %g\">\n<rect width=\"100%%\" height=\"100%%\" fill=\"%s\"/>\n"
               "<path fill=\"none\" stroke=\"%s\" stroke-width=\"%g\" stroke-linejoin=\"round\" "
               "d=\"",
               size, size, size, size, bg, fg, stroke);
  const auto pts = cm::Trace(*e, static_cast<std::size_t>(samples));
  for (std::size_t i = 0; i < pts.size(); i++) {
    std::fprintf(f, "%s%.2f %.2f", i == 0 ? "M" : " L", half + pts[i].x * scale,
                 half - pts[i].y * scale);
  }
  std::fprintf(f, " Z\"/>\n</svg>\n");
  if (f != stdout) std::fclose(f);
  return 0;
}
