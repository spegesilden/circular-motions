# Dear ImGui, vendored for tools/cm_view. See README.md here.
#
# No warnings turned up and SYSTEM includes: this code is not ours to fix, and fifty warnings on
# every build would teach everyone to ignore the output.
add_library(cm_imgui STATIC
  imgui/imgui.cpp
  imgui/imgui_draw.cpp
  imgui/imgui_tables.cpp
  imgui/imgui_widgets.cpp
  imgui/backends/imgui_impl_sdl3.cpp
  # NOT imgui/backends/imgui_impl_opengl3.cpp -- imgui_gl3_epoxy.cpp includes it.
  imgui_gl3_epoxy.cpp)
target_include_directories(cm_imgui SYSTEM PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/imgui
  ${CMAKE_CURRENT_SOURCE_DIR}/imgui/backends)
target_compile_definitions(cm_imgui PUBLIC IMGUI_DISABLE_DEMO_WINDOWS)
target_link_libraries(cm_imgui PUBLIC PkgConfig::CM_SDL3 PkgConfig::CM_EPOXY)
