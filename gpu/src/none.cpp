// cm/gpu.hpp without CUDA: CMake found no nvcc, or was told -DCM_GPU=OFF. Everything says so, and
// the callers fall back on, or report, that.

#include "cm/gpu.hpp"

namespace cm::gpu {
namespace {
constexpr const char* kWhy = "GPU: built without CUDA (no nvcc, or -DCM_GPU=OFF)";
}  // namespace

bool Available(std::string* about) {
  if (about) *about = kWhy;
  return false;
}

bool Warm(std::string* about) { return Available(about); }

bool Trace(const Epicycle&, std::size_t, std::vector<Vec2>* out, std::string* error) {
  out->clear();
  if (error) *error = kWhy;
  return false;
}

bool Trace(const SphereCurve&, std::size_t, std::vector<Vec3>* out, std::string* error) {
  out->clear();
  if (error) *error = kWhy;
  return false;
}

}  // namespace cm::gpu
