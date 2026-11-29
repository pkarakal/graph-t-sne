# Options.cmake -- every user-facing switch of the build, in one place.

option(TSNE_NATIVE      "Compile with -march=native"                          ON)
option(TSNE_STRICT_FP   "Disable FMA contraction (bit-identical backends)"    ON)
option(TSNE_BUILD_CILK  "Build the OpenCilk backend (needs OpenCilk)"         ON)
option(TSNE_CILKSAN     "Also build tsne_cilksan (Cilksan race detector)"     OFF)
option(TSNE_CLANG_TIDY  "Run clang-tidy (.clang-tidy) along with the compiler" OFF)
option(TSNE_BUILD_TESTS "Build unit tests and register CTest checks"          ON)

set(TSNE_SANITIZE "" CACHE STRING
    "Sanitizers, e.g. address;undefined or thread (debug/CI builds)")
set(TSNE_OPENCILK_ROOT "" CACHE PATH
    "OpenCilk install prefix (containing bin/clang++); searched if empty")
set(TSNE_DATA_DIR "${CMAKE_SOURCE_DIR}/data" CACHE PATH
    "Directory with <graph>.mat, <graph>-Y0.mat, <graph>-ref.mat (for tests)")

# Internal: the OpenCilk backend is configured as a separate CMake build of
# this same tree with OpenCilk's clang as the compiler (one CMake build can
# only have one C++ compiler). In that build only the Cilk targets exist.
option(TSNE_CILK_ONLY "internal: build only the OpenCilk backend" OFF)
mark_as_advanced(TSNE_CILK_ONLY)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()
