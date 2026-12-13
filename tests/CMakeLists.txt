# One executable per test group, each with its own main(); tests/check.hpp is the whole framework.
function(cm_add_test name)
  add_executable(${name} ${name}.cpp)
  target_link_libraries(${name} PRIVATE cm_core ${ARGN})
  target_compile_options(${name} PRIVATE -Wall -Wextra -Wpedantic -Wunused-const-variable)
  add_test(NAME ${name} COMMAND ${name})
endfunction()

cm_add_test(test_epicycle)    # positions, closure, symmetry order, parsing, formatting
cm_add_test(test_sphere)      # on the sphere, poles, closure, shadow = epicycle
cm_add_test(test_colour)      # ks palette, hue along t, a part per lobe or pass
cm_add_test(test_io cm_io)    # the SVG and OBJ writers, and WriteFile's overwrite policy
cm_add_test(test_gpu cm_gpu cm_io)  # the GPU's trace = the CPU's; skipped without a CUDA device
set_tests_properties(test_gpu PROPERTIES SKIP_RETURN_CODE 77)
