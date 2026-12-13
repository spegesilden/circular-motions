// The OBJ writer, moved here from cm_sphere unchanged in what it writes.

#include <cstdio>
#include <string>
#include <vector>

#include "cm/io.hpp"

namespace cm::io {

std::string Obj(const SphereCurve& c, std::size_t samples) { return Obj(c, Trace(c, samples)); }

std::string Obj(const SphereCurve& c, const std::vector<Vec3>& points) {
  const std::size_t samples = points.size();
  std::string out;
  char buf[128];
  std::snprintf(buf, sizeof buf, "# cm_sphere: p = %d, q = %d, R = %g, %zu samples; z is up\no curve\n",
                c.p, c.q, c.radius, samples);
  out += buf;
  for (const Vec3& v : points) {
    std::snprintf(buf, sizeof buf, "v %.9g %.9g %.9g\n", v.x, v.y, v.z);
    out += buf;
  }
  out += "l";
  for (std::size_t k = 1; k <= samples; k++) {
    std::snprintf(buf, sizeof buf, " %zu", k);
    out += buf;
  }
  out += " 1\n";
  return out;
}

}  // namespace cm::io
