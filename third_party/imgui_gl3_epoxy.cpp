// ImGui's OpenGL 3 backend, compiled against libepoxy instead of its own loader.
//
// Not a hack, and not a modified copy: the vendored backend is included here VERBATIM, into a
// translation unit that has already pulled in epoxy and set the flag that tells it not to bring
// its own gl3w. Upstream's imgui_impl_opengl3_loader.h describes this as the supported way --
// "you can '#define IMGUI_IMPL_OPENGL_LOADER_CUSTOM' and imgui_impl_opengl3.cpp WILL NOT BE
// USING OUR LOADER, AND INSTEAD EXPECT ANOTHER/YOUR LOADER TO BE AVAILABLE IN THE COMPILATION
// UNIT" -- which is exactly this file.
//
// The point is that third_party/imgui/ stays byte-identical to the release it came from, so
// updating it is a re-copy and a diff. Glue that belongs to us lives out here instead.
//
// Stage 5 chose epoxy (PLAN.md). Letting ImGui load GL a second way would not break anything,
// but it would put two sets of entry points in one process and two ways for a symbol to be
// missing, having already decided the question once.
//
// third_party/CMakeLists.txt compiles THIS file and not imgui_impl_opengl3.cpp. Compiling both
// defines every symbol in the backend twice.

#include <epoxy/gl.h>

#define IMGUI_IMPL_OPENGL_LOADER_CUSTOM
#include "imgui/backends/imgui_impl_opengl3.cpp"
