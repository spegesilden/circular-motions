# Command-line tools. They write files through io/ (cm_io), which core/ may not do, and --gpu
# traces through gpu/ (cm_gpu, CUDA or its stub).
add_executable(cm_svg cm_svg.cpp)
target_link_libraries(cm_svg PRIVATE cm_io cm_gpu)
target_compile_options(cm_svg PRIVATE -Wall -Wextra -Wpedantic -Wunused-const-variable)

add_executable(cm_sphere cm_sphere.cpp)
target_link_libraries(cm_sphere PRIVATE cm_io cm_gpu)
target_compile_options(cm_sphere PRIVATE -Wall -Wextra -Wpedantic -Wunused-const-variable)

# cm_view: the figure in a window, interactive. The only target with dependencies (SDL3, libepoxy
# and the vendored Dear ImGui in third_party/), so it is built only when they are found; without
# them the rest of the build is unaffected.
find_package(PkgConfig QUIET)
if(PKG_CONFIG_FOUND)
  pkg_check_modules(CM_SDL3 QUIET IMPORTED_TARGET sdl3)
  pkg_check_modules(CM_EPOXY QUIET IMPORTED_TARGET epoxy)
endif()
if(CM_SDL3_FOUND AND CM_EPOXY_FOUND)
  add_subdirectory(${PROJECT_SOURCE_DIR}/third_party ${CMAKE_CURRENT_BINARY_DIR}/third_party)
  add_executable(cm_view cm_view.cpp)
  find_package(Threads REQUIRED)  # cm_view starts CUDA on a thread at launch
  target_link_libraries(cm_view PRIVATE cm_io cm_gpu cm_imgui Threads::Threads)
  target_compile_options(cm_view PRIVATE -Wall -Wextra -Wpedantic -Wunused-const-variable)
else()
  message(STATUS "cm_view not built: needs sdl3 and epoxy (pkg-config)")
endif()
