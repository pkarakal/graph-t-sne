# Dependencies.cmake -- external libraries.
#   both builds:      HDF5 (C), Boost.Program_options, Boost.Test (if tests)
#   main build only:  Threads, OpenMP (the OpenCilk build needs neither)

find_package(HDF5 REQUIRED COMPONENTS C)
find_package(Boost 1.74 CONFIG REQUIRED COMPONENTS program_options)
if(TSNE_BUILD_TESTS)
  find_package(Boost 1.74 CONFIG COMPONENTS unit_test_framework)
endif()

if(NOT TSNE_CILK_ONLY)
  set(THREADS_PREFER_PTHREAD_FLAG ON)
  find_package(Threads REQUIRED)
  find_package(OpenMP REQUIRED COMPONENTS CXX)
endif()

# Several libomp versions can be installed side by side (Fedora ships one per
# LLVM release, registered in ld.so.conf.d). Give `target` a runpath to the
# libomp we linked against, so the loader does not pick whichever the cache
# lists first.
function(tsne_use_linked_libomp target)
  if(OpenMP_omp_LIBRARY)
    get_filename_component(dir "${OpenMP_omp_LIBRARY}" REALPATH)
    get_filename_component(dir "${dir}" DIRECTORY)
    set_target_properties(${target} PROPERTIES BUILD_RPATH "${dir}" INSTALL_RPATH "${dir}")
  endif()
endfunction()
