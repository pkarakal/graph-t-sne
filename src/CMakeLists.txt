# src/ -- the core library and the programs.
#   main build:      tsne_seq, tsne_pthreads, tsne_openmp, tsne_compare
#   OpenCilk build:  tsne_cilk (and tsne_cilksan with TSNE_CILKSAN)

# Core: I/O, options, error checks and CSV output. Everything else is
# header-only and compiled into each backend.
add_library(tsne_core STATIC
  core/io.cpp
  core/options.cpp
  core/report.cpp)
target_include_directories(tsne_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_include_directories(tsne_core SYSTEM PUBLIC ${HDF5_INCLUDE_DIRS})
target_compile_definitions(tsne_core PUBLIC ${HDF5_DEFINITIONS})
target_link_libraries(tsne_core PUBLIC tsne_flags ${HDF5_C_LIBRARIES}
                      PRIVATE Boost::program_options tsne_warnings)

# One executable per backend: backends/<name>.cpp holds its main().
function(tsne_backend name source)
  add_executable(${name} ${source})
  target_link_libraries(${name} PRIVATE tsne_core tsne_warnings ${ARGN})
endfunction()

if(TSNE_CILK_ONLY)
  tsne_backend(tsne_cilk backends/cilk.cpp)
  target_compile_options(tsne_cilk PRIVATE -fopencilk)
  target_link_options(tsne_cilk PRIVATE -fopencilk)
  if(TSNE_CILKSAN)
    # The Cilksan determinacy-race detector (slow: for testing only).
    tsne_backend(tsne_cilksan backends/cilk.cpp)
    target_compile_options(tsne_cilksan PRIVATE -fopencilk -fsanitize=cilk -g)
    target_link_options(tsne_cilksan PRIVATE -fopencilk -fsanitize=cilk)
    # Cilksan has no hooks for AVX2 masked gathers that -march=native emits.
    set_target_properties(tsne_cilksan PROPERTIES TSNE_NO_NATIVE ON)
  endif()
  return()
endif()

tsne_backend(tsne_seq      backends/seq.cpp)
tsne_backend(tsne_pthreads backends/pthreads.cpp Threads::Threads)
tsne_backend(tsne_openmp   backends/openmp.cpp   OpenMP::OpenMP_CXX)
tsne_use_linked_libomp(tsne_openmp)

add_executable(tsne_compare tools/compare.cpp)
target_link_libraries(tsne_compare PRIVATE tsne_core tsne_warnings Boost::program_options)
