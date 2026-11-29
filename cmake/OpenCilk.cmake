# OpenCilk.cmake -- build tsne_cilk with OpenCilk's clang.
#
# One CMake build has one C++ compiler, so the Cilk targets come from a nested
# build of this same source tree (ExternalProject) configured with
# TSNE_CILK_ONLY=ON and OpenCilk's clang. Its binaries land in the same bin/.
# Defines the target tsne_cilk_build when OpenCilk is found.

set(_cilk_hints ${TSNE_OPENCILK_ROOT} $ENV{OPENCILK_ROOT}
    $ENV{HOME}/.local/opt/opencilk-3.0.0 /opt/opencilk-3.0.0 /opt/opencilk
    /usr/local/opencilk)
find_program(TSNE_CILK_CXX NAMES clang++ HINTS ${_cilk_hints} PATH_SUFFIXES bin NO_DEFAULT_PATH)
find_program(TSNE_CILK_CC  NAMES clang   HINTS ${_cilk_hints} PATH_SUFFIXES bin NO_DEFAULT_PATH)

set(_is_cilk FALSE)
if(TSNE_CILK_CXX)
  execute_process(COMMAND ${TSNE_CILK_CXX} --version OUTPUT_VARIABLE _v ERROR_QUIET)
  if(_v MATCHES "OpenCilk")
    set(_is_cilk TRUE)
  endif()
endif()

if(NOT _is_cilk)
  message(WARNING "OpenCilk not found: tsne_cilk will not be built. "
                  "Set TSNE_OPENCILK_ROOT to the OpenCilk prefix.")
  return()
endif()

message(STATUS "OpenCilk: ${TSNE_CILK_CXX}")
include(ExternalProject)
ExternalProject_Add(tsne_cilk_build
  SOURCE_DIR  ${CMAKE_SOURCE_DIR}
  BINARY_DIR  ${CMAKE_BINARY_DIR}/cilk
  CMAKE_ARGS
    -DTSNE_CILK_ONLY=ON
    -DCMAKE_BUILD_TYPE=${CMAKE_BUILD_TYPE}
    -DCMAKE_C_COMPILER=${TSNE_CILK_CC}
    -DCMAKE_CXX_COMPILER=${TSNE_CILK_CXX}
    -DCMAKE_LINKER_TYPE=${CMAKE_LINKER_TYPE}
    -DCMAKE_RUNTIME_OUTPUT_DIRECTORY=${CMAKE_RUNTIME_OUTPUT_DIRECTORY}
    -DTSNE_NATIVE=${TSNE_NATIVE}
    -DTSNE_STRICT_FP=${TSNE_STRICT_FP}
    -DTSNE_BUILD_TESTS=${TSNE_BUILD_TESTS}
    -DTSNE_CILKSAN=${TSNE_CILKSAN}
    -DHDF5_C_COMPILER_EXECUTABLE=${HDF5_C_COMPILER_EXECUTABLE}
  BUILD_ALWAYS ON
  INSTALL_COMMAND "")
