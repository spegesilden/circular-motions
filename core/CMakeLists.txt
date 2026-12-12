# The model. No windowing, no graphics, no file I/O, no dependencies -- every test links this
# directly, and so will any parent project (CLAUDE.md, "The one structural rule").
add_library(cm_core STATIC
  src/epicycle.cpp
  src/sphere.cpp
  src/colour.cpp
)
add_library(cm::core ALIAS cm_core)
target_include_directories(cm_core PUBLIC include)
target_compile_options(cm_core PRIVATE -Wall -Wextra -Wpedantic -Wunused-const-variable)
