# CompilerSettings.cmake -- language level, linker, output layout, and the two
# interface targets every target links: tsne_flags (optimization, floating
# point, sanitizers) and tsne_warnings.

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Linker: CMAKE_LINKER_TYPE (MOLD, LLD, ...) is honoured natively by CMake
# >= 3.29; the presets select mold. Older CMake: pass -fuse-ld ourselves.
if(CMAKE_LINKER_TYPE AND CMAKE_VERSION VERSION_LESS 3.29)
  string(TOLOWER "${CMAKE_LINKER_TYPE}" _ld)
  add_link_options(-fuse-ld=${_ld})
endif()

if(NOT CMAKE_RUNTIME_OUTPUT_DIRECTORY)
  set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
endif()

# Warnings are private to each target (tests relax them for Boost.Test).
add_library(tsne_warnings INTERFACE)
target_compile_options(tsne_warnings INTERFACE -Wall -Wextra -Wpedantic)

add_library(tsne_flags INTERFACE)
target_compile_options(tsne_flags INTERFACE
  $<$<CONFIG:Release,RelWithDebInfo>:-O3>
  # Targets with property TSNE_NO_NATIVE set (tsne_cilksan) opt out.
  $<$<AND:$<BOOL:${TSNE_NATIVE}>,$<NOT:$<BOOL:$<TARGET_PROPERTY:TSNE_NO_NATIVE>>>>:-march=native>)

# -fno-math-errno lets the compiler inline sqrt/exp; we never read errno.
# No -ffast-math: it would let the compiler reassociate sums, and the four
# backends would then not agree bit for bit.
# -ffp-contract=off: no fused multiply-add contraction, so that binaries built
# by different compilers (system clang/gcc vs OpenCilk's clang) round alike.
# -fopenmp-simd: honour `omp simd` (vector reductions in the direct sum)
# without the OpenMP runtime.
target_compile_options(tsne_flags INTERFACE -fno-math-errno -fopenmp-simd
  $<$<BOOL:${TSNE_STRICT_FP}>:-ffp-contract=off>)

if(TSNE_SANITIZE)
  list(JOIN TSNE_SANITIZE "," _san)
  target_compile_options(tsne_flags INTERFACE -fsanitize=${_san} -fno-omit-frame-pointer)
  target_link_options(tsne_flags INTERFACE -fsanitize=${_san})
endif()
