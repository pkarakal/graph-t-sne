cmake_minimum_required(VERSION 3.25)
project(graph_tsne
  VERSION 1.0
  DESCRIPTION "One t-SNE gradient on large sparse graphs: sequential, Pthreads, OpenMP, OpenCilk"
  LANGUAGES C CXX)

# The build is split by concern:
#   cmake/Options.cmake           TSNE_* switches and cache variables
#   cmake/CompilerSettings.cmake  C++20, linker, output dir, tsne_flags/tsne_warnings
#   cmake/Dependencies.cmake      HDF5, Boost, Threads, OpenMP
#   cmake/FindClangTidy.cmake     clang-tidy alongside the compiler (TSNE_CLANG_TIDY)
#   cmake/OpenCilk.cmake          the nested OpenCilk build of tsne_cilk
#   src/CMakeLists.txt            tsne_core and the programs
#   tests/CMakeLists.txt          unit tests and CTest registrations
include(cmake/Options.cmake)
include(cmake/CompilerSettings.cmake)

# clang-tidy runs on every C/C++ target of this build (not on the nested
# OpenCilk build: clang-tidy does not know cilk_for).
if(TSNE_CLANG_TIDY AND NOT TSNE_CILK_ONLY)
  include(cmake/FindClangTidy.cmake)
  if(NOT CLANGTIDY_FOUND)
    message(FATAL_ERROR "TSNE_CLANG_TIDY=ON but clang-tidy was not found")
  endif()
endif()

include(cmake/Dependencies.cmake)

add_subdirectory(src)

if(TSNE_BUILD_CILK AND NOT TSNE_CILK_ONLY)
  include(cmake/OpenCilk.cmake)
endif()

if(TSNE_BUILD_TESTS)
  if(NOT TSNE_CILK_ONLY)
    enable_testing()
  endif()
  add_subdirectory(tests)
endif()
