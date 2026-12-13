// cm/io.hpp: the SVG and OBJ writers, and WriteFile's overwrite policy.

#include "cm/io.hpp"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "check.hpp"

namespace {

std::size_t Count(const std::string& s, const std::string& what) {
  std::size_t n = 0;
  for (std::size_t at = s.find(what); at != std::string::npos; at = s.find(what, at + 1)) n++;
  return n;
}

/// Every "M x y" and "L x y" in the document's path data.
std::vector<cm::Vec2> PathPoints(const std::string& svg) {
  std::vector<cm::Vec2> pts;
  for (std::size_t i = 0; i + 1 < svg.size(); i++) {
    if ((svg[i] != 'M' && svg[i] != 'L') || !(std::isdigit(static_cast<unsigned char>(svg[i + 1])) || svg[i + 1] == '-'))
      continue;
    char* end = nullptr;
    const double x = std::strtod(svg.c_str() + i + 1, &end);
    const double y = std::strtod(end, &end);
    pts.push_back({x, y});
    i = static_cast<std::size_t>(end - svg.c_str()) - 1;
  }
  return pts;
}

std::string ReadAll(const std::string& path) {
  std::string s;
  if (FILE* f = std::fopen(path.c_str(), "rb")) {
    char buf[256];
    for (std::size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) s.append(buf, n);
    std::fclose(f);
  }
  return s;
}

void CheckFlat() {
  // One arm, four samples, on a 100 px canvas: the reach circle at 95%, y flipped, closed with Z.
  cm::io::FlatSvg s;
  s.samples = 4;
  s.size = 100;
  CHECK(cm::io::Svg(*cm::Parse("1:1"), s) ==
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"100\" height=\"100\" "
        "viewBox=\"0 0 100 100\">\n<rect width=\"100%\" height=\"100%\" fill=\"#000000\"/>\n"
        "<path fill=\"none\" stroke=\"#f2f2f2\" stroke-width=\"1\" stroke-linejoin=\"round\" "
        "d=\"M97.50 50.00 L50.00 2.50 L2.50 50.00 L50.00 97.50 Z\"/>\n</svg>\n");

  s.light = true;
  const std::string light = cm::io::Svg(*cm::Parse("1:1"), s);
  CHECK(light.find("fill=\"#ffffff\"") != std::string::npos);
  CHECK(light.find("stroke=\"#111111\"") != std::string::npos);

  // A path per part: the rose is 8-fold. The runs join up: each starts where the last ended, and
  // the last ends where the first began, so the figure is still closed.
  const auto rose = *cm::Parse("1:1 0.5:-7 0.25:17");
  cm::io::FlatSvg part;
  part.colouring = cm::Colouring::kPerPart;
  const std::string parts = cm::io::Svg(rose, part);
  CHECK(Count(parts, "<path ") == 8);
  CHECK(Count(parts, "stroke=\"#") == 8);
  const auto pts = PathPoints(parts);
  CHECK(pts.size() == part.samples + 8);  // each run repeats the point it starts from
  CHECK(!pts.empty() && pts.front().x == pts.back().x && pts.front().y == pts.back().y);

  // Along t: a run per degree of hue.
  cm::io::FlatSvg along;
  along.colouring = cm::Colouring::kAlongT;
  CHECK(Count(cm::io::Svg(rose, along), "<path ") == 360);
}

void CheckSphere() {
  const cm::SphereCurve curve{3, 7, 1};
  const std::string plain = cm::io::Svg(curve);
  CHECK(Count(plain, "<path ") == 2);  // the back, dimmed, and the front
  CHECK(Count(plain, "stroke-opacity=\"0.25\"") == 1);
  CHECK(Count(plain, "<circle ") == 1);

  // cm_sphere's camera is on -y; the azimuth wraps.
  cm::io::SphereSvg turned;
  turned.azimuth = 270;
  CHECK(cm::io::Svg(curve, turned) == plain);
  turned.azimuth = -60;
  CHECK(cm::io::Svg(curve, turned) != plain);

  // From above the pole it is the shadow: every point the flat writer draws for Shadow(curve) is
  // one the sphere's preview draws, to the printed precision.
  cm::io::SphereSvg top;
  top.tilt = 90;
  top.samples = 600;
  cm::io::FlatSvg flat;
  flat.samples = 600;
  const auto above = PathPoints(cm::io::Svg(curve, top));
  const auto shadow = PathPoints(cm::io::Svg(cm::Shadow(curve), flat));
  CHECK(shadow.size() == flat.samples);
  std::size_t missing = 0;
  for (const cm::Vec2& p : shadow) {
    bool found = false;
    for (const cm::Vec2& q : above)
      if (std::abs(p.x - q.x) <= 0.011 && std::abs(p.y - q.y) <= 0.011) found = true;
    if (!found) missing++;
  }
  CHECK(missing == 0);
}

void CheckObj() {
  const cm::SphereCurve curve{2, 5, 1};
  const std::string obj = cm::io::Obj(curve, 10);
  CHECK(obj.rfind("# cm_sphere: p = 2, q = 5, R = 1, 10 samples; z is up\no curve\n", 0) == 0);
  CHECK(Count(obj, "\nv ") == 10);
  const std::string tail = "\nl 1 2 3 4 5 6 7 8 9 10 1\n";
  CHECK(obj.size() >= tail.size() && obj.compare(obj.size() - tail.size(), tail.size(), tail) == 0);
  // Every vertex on the sphere.
  for (std::size_t at = obj.find("\nv "); at != std::string::npos; at = obj.find("\nv ", at + 1)) {
    char* end = nullptr;
    const double x = std::strtod(obj.c_str() + at + 3, &end);
    const double y = std::strtod(end, &end);
    const double z = std::strtod(end, &end);
    CHECK_NEAR(std::sqrt(x * x + y * y + z * z), 1.0, 1e-8);
  }
}

void CheckWriteFile() {
  using cm::io::Overwrite;
  using cm::io::Written;
  const std::string path = "test_io_scratch.txt";  // in ctest's working directory, the build tree
  std::remove(path.c_str());
  std::string error;
  CHECK(cm::io::WriteFile(path, "first", Overwrite::kRefuse, &error) == Written::kOk);
  CHECK(ReadAll(path) == "first");
  // Refused, and left as it was.
  CHECK(cm::io::WriteFile(path, "second", Overwrite::kRefuse, &error) == Written::kExists);
  CHECK(error.rfind(path + ": ", 0) == 0);
  CHECK(ReadAll(path) == "first");
  CHECK(cm::io::WriteFile(path, "third", Overwrite::kAllow, &error) == Written::kOk);
  CHECK(ReadAll(path) == "third");
  std::remove(path.c_str());

  const std::string nowhere = "no-such-directory/x.svg";
  CHECK(cm::io::WriteFile(nowhere, "x", Overwrite::kAllow, &error) == Written::kFailed);
  CHECK(error.rfind(nowhere + ": ", 0) == 0);
  CHECK(cm::io::WriteFile(nowhere, "x", Overwrite::kRefuse) == Written::kFailed);
}

void CheckParseColouring() {
  cm::Colouring c = cm::Colouring::kSingle;
  CHECK(cm::io::ParseColouring("t", &c) && c == cm::Colouring::kAlongT);
  CHECK(cm::io::ParseColouring("part", &c) && c == cm::Colouring::kPerPart);
  CHECK(cm::io::ParseColouring("single", &c) && c == cm::Colouring::kSingle);
  CHECK(!cm::io::ParseColouring("rainbow", &c) && c == cm::Colouring::kSingle);
}

}  // namespace

int main() {
  CheckFlat();
  CheckSphere();
  CheckObj();
  CheckWriteFile();
  CheckParseColouring();
  return cm::test::Finish();
}
