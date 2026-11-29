# tests/ -- unit-test binaries and every CTest registration.
#
#   unit, unit_cilk           synthetic data, every backend            label unit
#   ref_<graph>_<backend>     real data against <graph>-ref.mat        label data/large
#   agree_<graph>_<backend>   bit-identical to the sequential results  label data/large
#   cilksan_k49               Cilksan finds no races                   label race
# data: k49_norm_10NN, com-Amazon; large: coPapersDBLP.

# ---------------------------------------------------------------- binaries
function(tsne_unit_tests name)
  if(NOT TARGET Boost::unit_test_framework)
    return()
  endif()
  add_executable(${name} unit_tests.cpp)
  target_link_libraries(${name} PRIVATE tsne_core Boost::unit_test_framework ${ARGN})
  target_compile_definitions(${name} PRIVATE BOOST_TEST_DYN_LINK)
  # No -Wpedantic: Boost.Test macros use __COUNTER__, flagged by recent clang.
  target_compile_options(${name} PRIVATE -Wall -Wextra)
endfunction()

if(TSNE_CILK_ONLY)
  # Built here, run by the main build's CTest (unit_cilk below).
  tsne_unit_tests(tsne_unit_cilk)
  if(TARGET tsne_unit_cilk)
    target_compile_definitions(tsne_unit_cilk PRIVATE TSNE_TEST_CILK)
    target_compile_options(tsne_unit_cilk PRIVATE -fopencilk)
    target_link_options(tsne_unit_cilk PRIVATE -fopencilk)
  endif()
  return()
endif()

tsne_unit_tests(tsne_unit Threads::Threads OpenMP::OpenMP_CXX)
if(TARGET tsne_unit)
  tsne_use_linked_libomp(tsne_unit)
  if("thread" IN_LIST TSNE_SANITIZE)
    # libomp is not TSan-instrumented: test the Pthreads code only.
    target_compile_definitions(tsne_unit PRIVATE TSNE_TEST_NO_OPENMP)
  endif()
endif()

# ---------------------------------------------------------------- tests
set(_bin ${CMAKE_RUNTIME_OUTPUT_DIRECTORY})

if(TARGET tsne_unit)
  add_test(NAME unit COMMAND tsne_unit)
  set_tests_properties(unit PROPERTIES LABELS unit)
endif()

set(_backends seq pthreads openmp)
if(TARGET tsne_cilk_build)
  list(APPEND _backends cilk)
  if(TARGET Boost::unit_test_framework)
    add_test(NAME unit_cilk COMMAND ${_bin}/tsne_unit_cilk)
    set_tests_properties(unit_cilk PROPERTIES LABELS unit ENVIRONMENT "CILK_NWORKERS=4")
  endif()
  if(TSNE_CILKSAN AND EXISTS "${TSNE_DATA_DIR}/k49_norm_10NN.mat")
    add_test(NAME cilksan_k49
             COMMAND ${_bin}/tsne_cilksan ${TSNE_DATA_DIR}/k49_norm_10NN --reps 1 --quiet --check)
    set_tests_properties(cilksan_k49 PROPERTIES LABELS race ENVIRONMENT "CILK_NWORKERS=1"
                         PASS_REGULAR_EXPRESSION "detected 0 distinct races")
  endif()
endif()

set(_out ${CMAKE_BINARY_DIR}/test-out)
file(MAKE_DIRECTORY ${_out})
foreach(g k49_norm_10NN com-Amazon coPapersDBLP)
  if(NOT EXISTS "${TSNE_DATA_DIR}/${g}.mat")
    continue()
  endif()
  set(_label data)
  if(g STREQUAL "coPapersDBLP")
    set(_label large)
  endif()
  foreach(b ${_backends})
    add_test(NAME ref_${g}_${b}
             COMMAND ${_bin}/tsne_${b} ${TSNE_DATA_DIR}/${g} --threads 4 --reps 1
                     --check --quiet --out ${_out}/${g}-${b}.h5)
    set_tests_properties(ref_${g}_${b} PROPERTIES
      LABELS ${_label} ENVIRONMENT "CILK_NWORKERS=4"
      FIXTURES_SETUP out_${g}_${b})
  endforeach()
  foreach(b ${_backends})
    if(NOT b STREQUAL "seq")
      add_test(NAME agree_${g}_${b}
               COMMAND ${_bin}/tsne_compare ${_out}/${g}-seq.h5 ${_out}/${g}-${b}.h5)
      set_tests_properties(agree_${g}_${b} PROPERTIES
        LABELS ${_label} FIXTURES_REQUIRED "out_${g}_seq;out_${g}_${b}")
    endif()
  endforeach()
endforeach()
