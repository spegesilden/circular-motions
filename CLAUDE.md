# Working in this repo

A C++17 library that generates decorative art from circular motion. Read this file before touching
anything.

## Commands

    cmake -S . -B build
    cmake --build build -j
    ctest --test-dir build --output-on-failure
    ./build/tools/cm_svg -o out.svg "1:1 0.5:-7 0.25:17"
    ./build/tools/cm_svg --gpu -o out.svg "1:1 0.5:-7 0.25:17"   # points traced with CUDA

## What this is for

Decorative figures, built to be pulled into sibling projects (koch-sierpinski, torus-viewer) through
`add_subdirectory(circular-motions)` and linking `cm::core`. It follows their conventions on purpose:
same C++ standard and flags, same layout, same test framework.

## The one structural rule

**`core/` must be free of windowing, graphics and file I/O.** No GL, no window handle, no `fstream`.
It is what every test links directly and what a parent project links into its own rules -- a
dependency here becomes a dependency there. Files are written in `io/`; tools and tests may do file
I/O too.

## Layout

    CMakeLists.txt   C++17, no dependencies. Tests and tools build only when this is the top-level
                     project (CM_BUILD_TESTS / CM_BUILD_TOOLS), so a parent gets the library only.
    core/
      include/cm/    public headers. epicycle.hpp: chains of rotating arms (circles on circles).
                     sphere.hpp: p/q curves on a sphere. colour.hpp: koch-sierpinski's palette
                     along a figure, as arithmetic on t.
      src/
    io/              cm_io (cm/io.hpp): the figures as files -- the epicycle SVG, the sphere's SVG
                     preview and OBJ, WriteFile. Depends on core/ only; built with the tools and
                     tests, never for a parent. The tools and cm_view all write through it.
    gpu/             cm_gpu (cm/gpu.hpp): Trace on an NVIDIA card, CUDA C kernels in trace.cu,
                     built --fmad=false so the points match core's. Without nvcc (or -DCM_GPU=OFF)
                     it is none.cpp, a stub that says why. Like io/, never built for a parent.
                     Only the points come from the GPU; io/ still writes the text. Behind
                     cm_svg/cm_sphere --gpu and cm_view's "on the GPU".
    tests/           check.hpp is the whole framework; one main() per test, cm_add_test().
                     test_gpu exits 77 (ctest SKIP) when there is no CUDA device.
    tools/           cm_svg: an epicycle as SVG (--colour). cm_sphere: a sphere curve as an SVG preview or OBJ.
                     cm_view: a sphere curve in 3D (the default) or an epicycle flat, in a
                     window, edited live, played (the pen moving, arms turning) and saved (SDL3 + epoxy;
                     skipped without).
    third_party/     Dear ImGui, byte for byte from koch-sierpinski, for cm_view only (README.md).
    docs/            example output.
