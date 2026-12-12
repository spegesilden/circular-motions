# third_party

Code this project did not write and does not maintain. It is used by `tools/cm_view` only: the
library (`core/`) and everything a parent project pulls in stay free of it. It is added from
`tools/`, and tools build only when this is the top-level project.

## imgui

**Dear ImGui v1.92.9b** (commit `f1cc2ae`), from <https://github.com/ocornut/imgui>, MIT, under
`imgui/LICENSE.txt`. Copied byte for byte from koch-sierpinski's `third_party/` (itself a copy of
torus-viewer's), which explains the choice of files and why it is committed rather than fetched (no
Arch package, no pkg-config file; committing keeps the build offline and reproducible). Keep all
three at the same release.

Nothing in `imgui/` is edited. `imgui_gl3_epoxy.cpp` is torus-viewer's glue, also unchanged: it
compiles ImGui's OpenGL 3 backend against libepoxy instead of the backend's own loader, so
`imgui/backends/imgui_impl_opengl3.cpp` is NOT compiled directly.
