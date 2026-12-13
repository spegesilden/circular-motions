// cm/gpu.hpp on CUDA. The kernels are plain CUDA C -- C structs, raw pointers, one thread per
// sample -- and below them a thin host side turns cm's types into those and back.
//
// Each kernel is the CPU's arithmetic from core/src (epicycle.cpp, sphere.cpp) term for term, in
// the same order: a thread takes one run of CM_EXACT_EVERY samples (cm::kExactEvery), starts it
// from Position's own cos and sin and rotates each angle on by its fixed step, as TraceInto does. The file is built with --fmad=false (gpu/CMakeLists.txt): a fused a * b + c rounds
// once where the CPU rounds twice, and the points would drift from cm::Trace's for no gain.

#include <cuda_runtime.h>

#include <cstdio>
#include <type_traits>

#include "cm/gpu.hpp"

/* ---- the device side: CUDA C ------------------------------------------------------------- */

#define CM_TAU 6.28318530717958647692

typedef struct {
  double radius;
  double frequency; /* a whole number; a double here because the CPU's int * double is one */
  double phase;
} CmArm;

#define CM_EXACT_EVERY 64ULL /* cm::kExactEvery, checked against it below */

/* Pen position at t = i / samples for every i, written as x, y pairs. A thread per run; the arms
   are the outer loop, each adding its term to the run's points in arm order, so every point is
   summed 0 + arm 0 + arm 1 + ... as the CPU sums it, with no per-arm state to keep. */
__global__ void CmEpicycleKernel(const CmArm* arms, int n_arms, unsigned long long samples,
                                 double* out) {
  const unsigned long long runs = (samples + CM_EXACT_EVERY - 1) / CM_EXACT_EVERY;
  const unsigned long long stride = (unsigned long long)gridDim.x * blockDim.x;
  for (unsigned long long run = (unsigned long long)blockIdx.x * blockDim.x + threadIdx.x;
       run < runs; run += stride) {
    const unsigned long long first = run * CM_EXACT_EVERY;
    const unsigned long long last = first + CM_EXACT_EVERY < samples ? first + CM_EXACT_EVERY
                                                                     : samples;
    for (unsigned long long i = first; i < last; i++) out[2 * i] = out[2 * i + 1] = 0;
    for (int k = 0; k < n_arms; k++) {
      double step_s, step_c, s, c;
      sincos(CM_TAU * arms[k].frequency / (double)samples, &step_s, &step_c);
      sincos(CM_TAU * (arms[k].frequency * ((double)first / (double)samples) + arms[k].phase), &s,
             &c);
      for (unsigned long long i = first; i < last; i++) {
        out[2 * i] += arms[k].radius * c;
        out[2 * i + 1] += arms[k].radius * s;
        const double next_c = c * step_c - s * step_s;
        s = s * step_c + c * step_s;
        c = next_c;
      }
    }
  }
}

/* The p/q curve on a sphere of radius r at t = i / samples, written as x, y, z triples. */
__global__ void CmSphereKernel(int p, int q, double r, unsigned long long samples, double* out) {
  const unsigned long long runs = (samples + CM_EXACT_EVERY - 1) / CM_EXACT_EVERY;
  const unsigned long long stride = (unsigned long long)gridDim.x * blockDim.x;
  const double n = (double)samples;
  double dt_s, dt_c, dp_s, dp_c;
  sincos(CM_TAU * p / n, &dt_s, &dt_c);
  sincos(CM_TAU * q / n, &dp_s, &dp_c);
  for (unsigned long long run = (unsigned long long)blockIdx.x * blockDim.x + threadIdx.x;
       run < runs; run += stride) {
    const unsigned long long first = run * CM_EXACT_EVERY;
    const unsigned long long last = first + CM_EXACT_EVERY < samples ? first + CM_EXACT_EVERY
                                                                     : samples;
    const double t = (double)first / n;
    double st, ct, sp, cp;
    sincos(CM_TAU * p * t, &st, &ct);
    sincos(CM_TAU * q * t, &sp, &cp);
    for (unsigned long long i = first; i < last; i++) {
      out[3 * i] = r * st * cp;
      out[3 * i + 1] = r * st * sp;
      out[3 * i + 2] = r * ct;
      const double next_ct = ct * dt_c - st * dt_s;
      st = st * dt_c + ct * dt_s;
      ct = next_ct;
      const double next_cp = cp * dp_c - sp * dp_s;
      sp = sp * dp_c + cp * dp_s;
      cp = next_cp;
    }
  }
}

/* ---- the host side ----------------------------------------------------------------------- */

namespace cm::gpu {
namespace {

// The kernels write doubles straight into the vectors' storage, so the types must be exactly
// that many doubles.
static_assert(sizeof(Vec2) == 2 * sizeof(double) && std::is_standard_layout_v<Vec2>);
static_assert(sizeof(Vec3) == 3 * sizeof(double) && std::is_standard_layout_v<Vec3>);
static_assert(CM_EXACT_EVERY == kExactEvery, "the kernels' runs are core's");

constexpr int kThreads = 256;

bool Fail(cudaError_t status, const char* what, std::string* error) {
  if (error) *error = std::string("GPU: ") + what + ": " + cudaGetErrorString(status);
  cudaGetLastError();  // clear it, so the next call starts clean
  return false;
}

/// A grid of enough blocks for a thread per run of kExactEvery samples, capped: the kernels stride
/// past the cap.
unsigned Blocks(std::size_t samples) {
  const std::size_t runs = (samples + kExactEvery - 1) / kExactEvery;
  const std::size_t blocks = (runs + kThreads - 1) / kThreads;
  return static_cast<unsigned>(blocks < 65535 ? blocks : 65535);
}

/// Device memory freed on every way out.
struct DeviceBuffer {
  void* p = nullptr;
  ~DeviceBuffer() {
    if (p) cudaFree(p);
  }
};

/// Runs `launch` into a device buffer of `doubles` doubles and copies them to `host`.
template <typename Launch>
bool Run(std::size_t doubles, void* host, Launch launch, std::string* error) {
  DeviceBuffer out;
  cudaError_t status = cudaMalloc(&out.p, doubles * sizeof(double));
  if (status != cudaSuccess) return Fail(status, "allocating the points", error);
  launch(static_cast<double*>(out.p));
  if ((status = cudaGetLastError()) != cudaSuccess) return Fail(status, "launching", error);
  status = cudaMemcpy(host, out.p, doubles * sizeof(double), cudaMemcpyDeviceToHost);
  if (status != cudaSuccess) return Fail(status, "running", error);
  return true;
}

}  // namespace

bool Available(std::string* about) {
  int count = 0;
  cudaError_t status = cudaGetDeviceCount(&count);
  if (status != cudaSuccess) return Fail(status, "no device", about);
  if (count == 0) {
    if (about) *about = "GPU: no CUDA device";
    return false;
  }
  int device = 0;
  cudaDeviceProp prop{};
  if ((status = cudaGetDevice(&device)) != cudaSuccess ||
      (status = cudaGetDeviceProperties(&prop, device)) != cudaSuccess)
    return Fail(status, "reading the device", about);
  if (about) *about = prop.name;
  return true;
}

bool Warm(std::string* about) {
  if (!Available(about)) return false;
  std::vector<Vec2> flat;
  std::vector<Vec3> sphere;
  std::string error;
  if (!Trace(Epicycle{{Arm{1, 1, 0}}}, 1, &flat, &error) ||
      !Trace(SphereCurve{}, 1, &sphere, &error)) {
    if (about) *about = error;
    return false;
  }
  return true;
}

bool Trace(const Epicycle& e, std::size_t samples, std::vector<Vec2>* out, std::string* error) {
  out->assign(samples, Vec2{});
  if (samples == 0) return true;
  std::vector<CmArm> arms;
  arms.reserve(e.arms.size());
  for (const Arm& a : e.arms) arms.push_back({a.radius, static_cast<double>(a.frequency), a.phase});
  DeviceBuffer device_arms;
  if (!arms.empty()) {
    cudaError_t status = cudaMalloc(&device_arms.p, arms.size() * sizeof(CmArm));
    if (status != cudaSuccess) return Fail(status, "allocating the arms", error);
    status = cudaMemcpy(device_arms.p, arms.data(), arms.size() * sizeof(CmArm),
                        cudaMemcpyHostToDevice);
    if (status != cudaSuccess) return Fail(status, "copying the arms", error);
  }
  return Run(
      2 * samples, out->data(),
      [&](double* points) {
        CmEpicycleKernel<<<Blocks(samples), kThreads>>>(static_cast<const CmArm*>(device_arms.p),
                                                        static_cast<int>(arms.size()), samples,
                                                        points);
      },
      error);
}

bool Trace(const SphereCurve& c, std::size_t samples, std::vector<Vec3>* out, std::string* error) {
  out->assign(samples, Vec3{});
  if (samples == 0) return true;
  return Run(
      3 * samples, out->data(),
      [&](double* points) {
        CmSphereKernel<<<Blocks(samples), kThreads>>>(c.p, c.q, c.radius, samples, points);
      },
      error);
}

}  // namespace cm::gpu
