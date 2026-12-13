#pragma once

// The trace on the graphics card: cm::Trace's points, computed by an NVIDIA GPU through CUDA, one
// thread per sample. The kernels are CUDA C (gpu/src/trace.cu). Only the numbers move to the
// card -- turning them into an SVG or an OBJ is text, and stays on the CPU in cm_io, which takes
// the points through its Svg/Obj overloads for a trace already made (cm/io.hpp).
//
// Not part of core/: CUDA is a dependency, and a parent project links cm::core alone (CLAUDE.md,
// "The one structural rule"). Built, like io/, only beside the tools and tests. Without nvcc the
// library still builds, as a stub whose Available() says why, so callers need no #ifdef.
//
// The points match the CPU's to within a few units in the last place: the same arithmetic in the
// same order -- runs of cm::kExactEvery samples, each started from Position's cos and sin and
// rotated on -- with fused multiply-add turned off, so only CUDA's cos and sin differ from libm's.
// After the writers round to 2 (SVG) or 9 (OBJ) digits the files are, in practice, the same bytes.

#include <cstddef>
#include <string>
#include <vector>

#include "cm/epicycle.hpp"
#include "cm/sphere.hpp"

namespace cm::gpu {

/// Whether there is a CUDA device to trace on. `*about` (when given) gets its name, or why not.
bool Available(std::string* about = nullptr);

/// Available(about), then the GPU made ready to trace: CUDA's context created and both kernels
/// loaded, by tracing one sample of each. That costs about 100 ms once per process, which the
/// first Trace would otherwise pay. For a program that can do it early, on a thread of its own
/// (cm_view does, at launch). False, with `*about` saying why, when there is no GPU to use.
bool Warm(std::string* about = nullptr);

/// Trace(e, samples) on the GPU, into `*out`. False, with `*error` saying why, when it cannot be.
bool Trace(const Epicycle& e, std::size_t samples, std::vector<Vec2>* out,
           std::string* error = nullptr);

/// Trace(c, samples) on the GPU, as the flat one.
bool Trace(const SphereCurve& c, std::size_t samples, std::vector<Vec3>* out,
           std::string* error = nullptr);

}  // namespace cm::gpu
