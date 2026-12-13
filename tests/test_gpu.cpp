// cm/gpu.hpp: the GPU's trace is the CPU's, to within a few units in the last place, and the files
// written from it are the same bytes. Skipped (ctest's SKIP, exit 77) with no CUDA device, or with
// gpu/ built as its stub.

#include <cmath>
#include <cstdio>
#include <future>
#include <string>
#include <vector>

#include "check.hpp"
#include "cm/epicycle.hpp"
#include "cm/gpu.hpp"
#include "cm/io.hpp"
#include "cm/sphere.hpp"

namespace {

constexpr double kTol = 1e-13;  // a few ulps of a coordinate near 1

void FlatMatches(const cm::Epicycle& e, std::size_t samples) {
  std::vector<cm::Vec2> gpu;
  std::string error;
  CHECK(cm::gpu::Trace(e, samples, &gpu, &error));
  const auto cpu = cm::Trace(e, samples);
  CHECK(gpu.size() == cpu.size());
  if (gpu.size() != cpu.size()) return;
  double worst = 0;
  for (std::size_t i = 0; i < cpu.size(); i++)
    worst = std::fmax(worst, std::fmax(std::abs(gpu[i].x - cpu[i].x), std::abs(gpu[i].y - cpu[i].y)));
  CHECK_NEAR(worst, 0, kTol * cm::Reach(e));
}

void SphereMatches(const cm::SphereCurve& c, std::size_t samples) {
  std::vector<cm::Vec3> gpu;
  std::string error;
  CHECK(cm::gpu::Trace(c, samples, &gpu, &error));
  const auto cpu = cm::Trace(c, samples);
  CHECK(gpu.size() == cpu.size());
  if (gpu.size() != cpu.size()) return;
  double worst = 0;
  for (std::size_t i = 0; i < cpu.size(); i++) {
    worst = std::fmax(worst, std::abs(gpu[i].x - cpu[i].x));
    worst = std::fmax(worst, std::abs(gpu[i].y - cpu[i].y));
    worst = std::fmax(worst, std::abs(gpu[i].z - cpu[i].z));
  }
  CHECK_NEAR(worst, 0, kTol * c.radius);
}

}  // namespace

int main() {
  std::string about;
  if (!cm::gpu::Available(&about)) {
    std::printf("skipped: %s\n", about.c_str());
    return 77;
  }
  std::printf("on %s\n", about.c_str());

  // Warm: ready, on a thread of its own as cm_view runs it, naming the same card.
  std::string warm;
  CHECK(std::async(std::launch::async, [&] { return cm::gpu::Warm(&warm); }).get());
  CHECK(warm == about);

  const auto rose = *cm::Parse("1:1 0.5:-7 0.25:17");
  FlatMatches(rose, 4000);
  FlatMatches(*cm::Parse("1:3:0.1 0.7:-11:0.3 0.2:40 0.05:-123:0.9"), 100003);  // not a block multiple
  FlatMatches(*cm::Parse("2:5"), 1);
  SphereMatches({3, 7, 1}, 4000);
  SphereMatches({1, 12, 2.5}, 100003);
  SphereMatches({-4, 9, 1}, 7);

  // No samples: empty, and still a success.
  std::vector<cm::Vec2> none{{1, 2}};
  CHECK(cm::gpu::Trace(rose, 0, &none));
  CHECK(none.empty());

  // The files: the bytes cm_svg and cm_sphere write without --gpu.
  std::vector<cm::Vec2> flat;
  CHECK(cm::gpu::Trace(rose, 4000, &flat));
  CHECK(cm::io::Svg(rose, flat) == cm::io::Svg(rose));
  cm::io::FlatSvg part;
  part.colouring = cm::Colouring::kPerPart;
  CHECK(cm::io::Svg(rose, flat, part) == cm::io::Svg(rose, part));
  const cm::SphereCurve curve{3, 7, 1};
  std::vector<cm::Vec3> round;
  CHECK(cm::gpu::Trace(curve, 4000, &round));
  CHECK(cm::io::Svg(curve, round) == cm::io::Svg(curve));
  CHECK(cm::io::Obj(curve, round) == cm::io::Obj(curve));

  return cm::test::Finish();
}
