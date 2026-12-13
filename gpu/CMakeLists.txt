# The trace on the GPU (cm/gpu.hpp), CUDA C kernels. Like io/, built only beside the tools and
# tests, so a parent project still gets cm::core alone. CUDA is the top-level CMakeLists' to
# enable; without it this is a stub that says so, and the tools' --gpu reports it.
if(CM_HAVE_CUDA)
  add_library(cm_gpu STATIC src/trace.cu)
  # --fmad=false: no fused multiply-add, so the points round as the CPU's do (src/trace.cu).
  target_compile_options(cm_gpu PRIVATE
    $<$<COMPILE_LANGUAGE:CUDA>:--fmad=false -Xcompiler=-Wall,-Wextra>)
else()
  add_library(cm_gpu STATIC src/none.cpp)
  target_compile_options(cm_gpu PRIVATE -Wall -Wextra -Wpedantic -Wunused-const-variable)
endif()
add_library(cm::gpu ALIAS cm_gpu)
target_include_directories(cm_gpu PUBLIC include)
target_link_libraries(cm_gpu PUBLIC cm_core)
