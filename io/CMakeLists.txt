# The figures as files (cm/io.hpp). core/ makes the numbers and never opens a file (CLAUDE.md,
# "The one structural rule"); this is where they become an SVG or an OBJ. No dependencies beyond
# core/. Built only beside the tools and tests, so a parent project still gets cm::core alone.
add_library(cm_io STATIC
  src/svg.cpp
  src/obj.cpp
  src/file.cpp
)
add_library(cm::io ALIAS cm_io)
target_include_directories(cm_io PUBLIC include)
target_link_libraries(cm_io PUBLIC cm_core)
target_compile_options(cm_io PRIVATE -Wall -Wextra -Wpedantic -Wunused-const-variable)
# The SVG writers format the path data on every core (src/svg.cpp).
find_package(Threads REQUIRED)
target_link_libraries(cm_io PRIVATE Threads::Threads)
