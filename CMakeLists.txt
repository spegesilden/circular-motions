cmake_minimum_required(VERSION 3.16)
project(circular_motions LANGUAGES CXX)

# The same settings as koch-sierpinski and torus-viewer, so this tree can be pulled into either
# with add_subdirectory() and compile under its rules unchanged.
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Top level means someone ran cmake on this directory itself; otherwise a parent project included
# it, and it wants the library and nothing else -- not our tests, not our tools.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  set(CM_TOP_LEVEL ON)
else()
  set(CM_TOP_LEVEL OFF)
endif()
if(CM_TOP_LEVEL AND NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(CM_BUILD_TESTS "Build the circular-motions tests" ${CM_TOP_LEVEL})
option(CM_BUILD_TOOLS "Build the circular-motions command-line tools" ${CM_TOP_LEVEL})

add_subdirectory(core)

# The figures as files, and the trace on the GPU, for the tools and tests; a parent project gets
# neither. CUDA is optional: without nvcc (or with -DCM_GPU=OFF) gpu/ builds as a stub.
if(CM_BUILD_TOOLS OR CM_BUILD_TESTS)
  add_subdirectory(io)
  option(CM_GPU "Trace on an NVIDIA GPU (CUDA) when nvcc is found" ON)
  set(CM_HAVE_CUDA OFF)
  if(CM_GPU)
    include(CheckLanguage)
    check_language(CUDA)
    if(CMAKE_CUDA_COMPILER)
      # This machine's card unless told otherwise; "native" needs CMake 3.24 and a GPU at build time.
      if(NOT DEFINED CMAKE_CUDA_ARCHITECTURES AND CMAKE_VERSION VERSION_GREATER_EQUAL 3.24)
        set(CMAKE_CUDA_ARCHITECTURES native)
      endif()
      enable_language(CUDA)
      set(CMAKE_CUDA_STANDARD 17)
      set(CMAKE_CUDA_STANDARD_REQUIRED ON)
      set(CM_HAVE_CUDA ON)
    endif()
  endif()
  if(NOT CM_HAVE_CUDA)
    message(STATUS "cm_gpu is a stub: no CUDA compiler (or CM_GPU off); --gpu will say so")
  endif()
  add_subdirectory(gpu)
endif()

if(CM_BUILD_TOOLS)
  add_subdirectory(tools)
endif()

if(CM_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
