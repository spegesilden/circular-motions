# Command-line tools. They may do file I/O, which core/ may not.
add_executable(cm_svg cm_svg.cpp)
target_link_libraries(cm_svg PRIVATE cm_core)
target_compile_options(cm_svg PRIVATE -Wall -Wextra -Wpedantic -Wunused-const-variable)

add_executable(cm_sphere cm_sphere.cpp)
target_link_libraries(cm_sphere PRIVATE cm_core)
target_compile_options(cm_sphere PRIVATE -Wall -Wextra -Wpedantic -Wunused-const-variable)
