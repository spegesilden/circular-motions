// The SVG writers, moved here from cm_svg and cm_sphere unchanged in what they write.
//
// The path data is most of the time and nearly all of the bytes, and each point's text depends on
// that point alone, so it is written in pieces on every core (Pieces) and joined in order: the
// same bytes as one thread would write.

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <exception>
#include <mutex>
#include <string>
#include <thread>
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

/// Points (or segments) a piece holds: enough that a thread's start-up is small beside it.
constexpr std::size_t kPiece = 16384;

/// A stretch [first, last) of a path's points or segments, cut to at most kPiece. `start` is
/// where its path starts, which a piece needs to know whether it begins the path.
struct Piece {
  std::size_t first, last, start;
};

/// [first, last) cut into pieces, onto the end of `pieces`.
void Cut(std::size_t first, std::size_t last, std::size_t start, std::vector<Piece>* pieces) {
  for (std::size_t a = first; a < last; a += kPiece)
    pieces->push_back({a, std::min(last, a + kPiece), start});
}

/// format(piece, &text) for every piece, each into its own string, returned in order. On every
/// core when there are at least two pieces; each thread writes only the strings it takes, so the
/// result is the same as one thread's. An exception in any thread is rethrown here.
template <typename Format>
std::vector<std::string> Pieces(const std::vector<Piece>& pieces, Format format) {
  std::vector<std::string> text(pieces.size());
  const unsigned cores = std::max(1u, std::thread::hardware_concurrency());
  const std::size_t threads = std::min<std::size_t>(cores, pieces.size());
  if (threads <= 1) {
    for (std::size_t k = 0; k < pieces.size(); k++) format(pieces[k], &text[k]);
    return text;
  }
  std::atomic<std::size_t> next{0};
  std::mutex failing;
  std::exception_ptr failed;
  const auto work = [&] {
    try {
      for (std::size_t k; (k = next++) < pieces.size();) format(pieces[k], &text[k]);
    } catch (...) {
      const std::lock_guard<std::mutex> lock(failing);
      if (!failed) failed = std::current_exception();
      next = pieces.size();  // the others stop at their next piece
    }
  };
  std::vector<std::thread> pool;
  pool.reserve(threads - 1);
  try {
    for (std::size_t t = 1; t < threads; t++) pool.emplace_back(work);
  } catch (...) {
    // No more threads to be had: this one and those already started do the rest.
  }
  work();
  for (std::thread& t : pool) t.join();
  if (failed) std::rethrow_exception(failed);
  return text;
}

/// The SVG path data of the segments i -> i+1 (wrapping), for i in [first, last) of a run that
/// starts at `start`, whose midpoint is on the wanted side of the sphere: a stretch of such
/// segments is one subpath. Every subpath begins " M"; the run's first one loses its space when
/// the pieces are joined (Subpaths).
void SubpathPiece(const std::vector<Vec3>& pts, const std::vector<double>& sx,
                  const std::vector<double>& sy, Vec3 eye, bool front, const Piece& piece,
                  std::string* d) {
  const std::size_t n = pts.size();
  const auto shown = [&](std::size_t i) {
    const std::size_t j = (i + 1) % n;
    const Vec3 mid{(pts[i].x + pts[j].x) / 2, (pts[i].y + pts[j].y) / 2,
                   (pts[i].z + pts[j].z) / 2};
    return (Dot(mid, eye) >= 0) == front;
  };
  // Open if the segment before this piece, in the same run, was drawn.
  bool open = piece.first > piece.start && shown(piece.first - 1);
  for (std::size_t i = piece.first; i < piece.last; i++) {
    if (!shown(i)) {
      open = false;
      continue;
    }
    if (!open) {
      Append(*d, " M%.2f %.2f", sx[i], sy[i]);
      open = true;
    }
    Append(*d, " L%.2f %.2f", sx[(i + 1) % n], sy[(i + 1) % n]);
  }
}

/// The path data of every run, on the wanted side, as SubpathPiece for each run whole.
std::vector<std::string> Subpaths(const std::vector<Vec3>& pts, const std::vector<double>& sx,
                                  const std::vector<double>& sy, Vec3 eye, bool front,
                                  const std::vector<Run>& runs) {
  std::vector<Piece> pieces;
  std::vector<std::size_t> begins;  // the run's first piece
  for (const Run& run : runs) {
    begins.push_back(pieces.size());
    Cut(run.first, run.last, run.first, &pieces);
  }
  begins.push_back(pieces.size());
  const auto text = Pieces(pieces, [&](const Piece& piece, std::string* d) {
    SubpathPiece(pts, sx, sy, eye, front, piece, d);
  });
  std::vector<std::string> d(runs.size());
  for (std::size_t r = 0; r < runs.size(); r++) {
    for (std::size_t k = begins[r]; k < begins[r + 1]; k++) d[r] += text[k];
    if (!d[r].empty()) d[r].erase(0, 1);  // "M", not " M", to begin the path data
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
  // The points of each path, `i` from piece.first to piece.last, the point i % n: "M" where the
  // path starts, " L" after.
  const std::size_t n = pts.size();
  const auto points = [&](const std::vector<Piece>& pieces) {
    return Pieces(pieces, [&](const Piece& piece, std::string* text) {
      for (std::size_t i = piece.first; i < piece.last; i++)
        Append(*text, "%s%.2f %.2f", i == piece.start ? "M" : " L", half + pts[i % n].x * scale,
               half - pts[i % n].y * scale);
    });
  };
  if (s.colouring == Colouring::kSingle) {
    // One closed path, as before colour existed: the same bytes for the same spec.
    Append(out,
           "<path fill=\"none\" stroke=\"%s\" stroke-width=\"%g\" stroke-linejoin=\"round\" "
           "d=\"",
           fg, s.stroke);
    std::vector<Piece> pieces;
    Cut(0, n, 0, &pieces);
    for (const std::string& text : points(pieces)) out += text;
    out += " Z\"/>\n</svg>\n";
    return out;
  }
  // A path per run of one colour, its points first to last inclusive (the run's segments' ends).
  // Round caps hide the joins between runs. The palette is for a dark ground; on light it is the
  // same hues, which still read on white.
  Append(out,
         "<g fill=\"none\" stroke-width=\"%g\" stroke-linejoin=\"round\" "
         "stroke-linecap=\"round\">\n",
         s.stroke);
  const auto runs = ColourRuns(s.colouring, Parts(e), n, Rgb{});
  std::vector<Piece> pieces;
  std::vector<std::size_t> begins;  // the run's first piece
  for (const Run& run : runs) {
    begins.push_back(pieces.size());
    Cut(run.first, run.last + 1, run.first, &pieces);
  }
  begins.push_back(pieces.size());
  const auto text = points(pieces);
  for (std::size_t r = 0; r < runs.size(); r++) {
    Append(out, "<path stroke=\"%s\" d=\"", Hex(runs[r].colour).c_str());
    for (std::size_t k = begins[r]; k < begins[r + 1]; k++) out += text[k];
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
    const auto d = Subpaths(pts, sx, sy, eye, front, runs);
    for (std::size_t r = 0; r < runs.size(); r++) {
      if (runs.size() > 1 && d[r].empty()) continue;  // this run is all on the other side
      Append(out, "<path stroke=\"%s\"%s stroke-width=\"1\" d=\"", Hex(runs[r].colour).c_str(),
             extra);
      out += d[r];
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
