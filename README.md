# circular-motions

Decorative art from circular motion. Each figure is a chain of arms, each turning at its own whole-number
rate on the end of the one before. The pen at the tip traces a closed curve.

    cmake -S . -B build && cmake --build build -j
    ./build/tools/cm_svg -o rose.svg "1:1 0.5:-7 0.25:17"

An arm is `radius:frequency[:phase]`. Phase is in turns, and a negative frequency turns clockwise. The figure's
rotational symmetry is the gcd of the differences between frequencies: 1, -7 and 17 give 8-fold.

![example](docs/example.svg)

## On the graphics card

With CUDA installed (nvcc found by CMake), `cm_svg --gpu`, `cm_sphere --gpu` and `cm_view`'s "on the GPU"
checkbox trace the points on an NVIDIA card. The SVG and OBJ text is still written on the CPU, and the files
are the same bytes as without `--gpu`. `-DCM_GPU=OFF` builds without CUDA.

## Using it from another CMake project

    add_subdirectory(path/to/circular-motions)
    target_link_libraries(your_target PRIVATE cm::core)

Tests and tools are skipped when it is included this way.
