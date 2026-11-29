# Measurements: mi-notebook-pro

```
date: 2026-11-21T21:44:07+02:00
host: mi-notebook-pro
CPU(s):                                  8
Model name:                              Intel(R) Core(TM) i7-8550U CPU @ 1.80GHz
Thread(s) per core:                      2
Core(s) per socket:                      4
Socket(s):                               1
CPU(s) scaling MHz:                      42%
CPU max MHz:                             4000.0000
CPU min MHz:                             400.0000
L1d cache:                               128 KiB (4 instances)
L1i cache:                               128 KiB (4 instances)
L2 cache:                                1 MiB (4 instances)
L3 cache:                                8 MiB (1 instance)
Vulnerability L1tf:                      Mitigation; PTE Inversion; VMX conditional cache flushes, SMT vulnerable
               total        used        free      shared  buff/cache   available
Mem:            15Gi       6.9Gi       3.6Gi       565Mi       5.8Gi       8.6Gi
Linux 7.2.15-200.fc44.x86_64 x86_64

CMAKE_BUILD_TYPE:STRING=Release
CMAKE_CXX_COMPILER:UNINITIALIZED=clang++
CMAKE_CXX_COMPILER_AR:FILEPATH=/usr/bin/llvm-ar-22
CMAKE_CXX_COMPILER_CLANG_SCAN_DEPS:FILEPATH=/usr/bin/clang-scan-deps-22
CMAKE_CXX_COMPILER_RANLIB:FILEPATH=/usr/bin/llvm-ranlib-22
CMAKE_LINKER_TYPE:UNINITIALIZED=MOLD
TSNE_CILK_CXX:FILEPATH=/home/pkarakal/.local/opt/opencilk-3.0.0/bin/clang++
TSNE_NATIVE:BOOL=ON
TSNE_STRICT_FP:BOOL=ON
//ADVANCED property for variable: CMAKE_CXX_COMPILER
CMAKE_CXX_COMPILER-ADVANCED:INTERNAL=1
//ADVANCED property for variable: CMAKE_CXX_COMPILER_AR
CMAKE_CXX_COMPILER_AR-ADVANCED:INTERNAL=1
//ADVANCED property for variable: CMAKE_CXX_COMPILER_CLANG_SCAN_DEPS
CMAKE_CXX_COMPILER_CLANG_SCAN_DEPS-ADVANCED:INTERNAL=1
//ADVANCED property for variable: CMAKE_CXX_COMPILER_RANLIB
CMAKE_CXX_COMPILER_RANLIB-ADVANCED:INTERNAL=1
clang version 22.1.8 (Fedora 22.1.8-4.fc44)
clang version 19.1.7 (https://github.com/OpenCilk/opencilk-project cd8ccfc1fd8293654dde7bf26657f08f89c7e54b)

compile command (tsne_openmp):
"command": "/usr/lib64/ccache/clang++ -I/home/pkarakal/Desktop/Projects/ECE/pds/graph-t-sne/src -O3 -DNDEBUG -std=c++20 -O3 -march=native -fno-math-errno -fopenmp-simd -ffp-contract=off -Wall -Wextra -Wpedantic -fopenmp=libomp -o CMakeFiles/tsne_openmp.dir/src/backends/openmp.cpp.o -c /home/pkarakal/Desktop/Projects/ECE/pds/graph-t-sne/src/backends/openmp.cpp"
```

## Phase times (min over repetitions, ms)

### k49_norm_10NN (n = 38,547, nnz = 618,158)

| phase | seq p=1 | pthreads p=1 | pthreads p=2 | pthreads p=4 | pthreads p=8 | openmp p=1 | openmp p=2 | openmp p=4 | openmp p=8 | cilk p=1 | cilk p=2 | cilk p=4 | cilk p=8 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| P | 194.77 | 192.47 | 93.35 | 52.29 | 43.34 | 186.60 | 94.89 | 48.69 | 42.13 | 182.19 | 95.97 | 52.38 | 42.79 |
| P/perplexity | 155.55 | 159.94 | 78.19 | 43.57 | 37.52 | 146.96 | 79.59 | 40.11 | 36.00 | 147.65 | 78.96 | 43.69 | 36.43 |
| P/symmetrize | 35.69 | 32.54 | 15.16 | 7.76 | 5.59 | 29.72 | 15.30 | 8.37 | 6.13 | 34.54 | 16.29 | 8.55 | 6.37 |
| attraction | 4.16 | 3.69 | 1.85 | 0.95 | 0.84 | 3.37 | 1.87 | 1.07 | 0.90 | 3.94 | 1.89 | 0.93 | 0.82 |
| centers_of_mass | 0.19 | 0.19 | 0.15 | 0.11 | 0.12 | 0.21 | 0.12 | 0.10 | 0.11 | 0.20 | 0.12 | 0.09 | 0.10 |
| gradient | 0.09 | 0.10 | 0.07 | 0.07 | 0.10 | 0.10 | 0.09 | 0.07 | 0.10 | 0.09 | 0.08 | 0.07 | 0.09 |
| tree_build | 3.00 | 2.89 | 2.58 | 2.44 | 2.53 | 3.12 | 2.18 | 2.10 | 2.35 | 2.96 | 2.35 | 2.11 | 2.11 |
| tree_build/bbox_morton | 0.57 | 0.53 | 0.34 | 0.24 | 0.32 | 0.47 | 0.27 | 0.21 | 0.30 | 0.58 | 0.32 | 0.25 | 0.27 |
| tree_build/sort | 1.69 | 1.57 | 1.53 | 1.46 | 1.48 | 1.71 | 1.38 | 1.46 | 1.58 | 1.58 | 1.49 | 1.43 | 1.41 |
| tree_build/topology | 0.72 | 0.77 | 0.67 | 0.68 | 0.60 | 0.82 | 0.53 | 0.42 | 0.47 | 0.79 | 0.52 | 0.42 | 0.42 |
| walk | 128.17 | 129.57 | 65.62 | 33.83 | 28.66 | 125.04 | 64.33 | 33.67 | 29.06 | 127.92 | 63.61 | 32.99 | 28.95 |

### com-Amazon (n = 334,863, nnz = 1,851,744)

| phase | seq p=1 | pthreads p=1 | pthreads p=2 | pthreads p=4 | pthreads p=8 | openmp p=1 | openmp p=2 | openmp p=4 | openmp p=8 | cilk p=1 | cilk p=2 | cilk p=4 | cilk p=8 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| P | 24.62 | 29.32 | 12.84 | 7.34 | 7.42 | 26.43 | 13.99 | 7.91 | 7.82 | 23.04 | 12.80 | 7.87 | 8.20 |
| P/perplexity | 8.25 | 7.98 | 4.48 | 2.66 | 2.34 | 7.96 | 4.84 | 2.66 | 2.40 | 8.06 | 4.55 | 2.74 | 2.51 |
| P/symmetrize | 15.98 | 21.34 | 8.09 | 4.30 | 5.08 | 17.61 | 9.15 | 4.47 | 5.42 | 14.98 | 8.25 | 5.07 | 5.32 |
| attraction | 16.66 | 17.77 | 8.52 | 4.80 | 4.74 | 18.85 | 10.13 | 4.35 | 4.80 | 16.23 | 8.59 | 4.90 | 4.76 |
| centers_of_mass | 1.38 | 1.95 | 1.04 | 0.69 | 0.68 | 1.80 | 1.13 | 0.70 | 0.64 | 1.62 | 0.96 | 0.64 | 0.62 |
| gradient | 0.97 | 1.15 | 0.85 | 0.83 | 0.97 | 1.22 | 1.17 | 0.80 | 1.20 | 1.18 | 0.82 | 0.88 | 0.86 |
| tree_build | 26.19 | 34.18 | 16.14 | 13.57 | 11.74 | 29.41 | 16.55 | 11.48 | 10.37 | 26.04 | 15.14 | 11.28 | 13.26 |
| tree_build/bbox_morton | 4.86 | 4.85 | 2.54 | 1.49 | 1.21 | 5.41 | 2.78 | 1.42 | 1.13 | 4.97 | 2.64 | 1.59 | 1.23 |
| tree_build/sort | 15.19 | 19.85 | 9.55 | 8.50 | 7.70 | 16.46 | 9.31 | 6.73 | 6.65 | 14.89 | 8.45 | 6.92 | 8.88 |
| tree_build/topology | 5.93 | 8.12 | 4.05 | 3.19 | 2.72 | 7.38 | 4.43 | 2.83 | 2.59 | 6.19 | 4.04 | 2.73 | 3.05 |
| walk | 1504.42 | 1719.93 | 782.83 | 399.55 | 356.83 | 1563.32 | 774.47 | 410.03 | 341.93 | 1494.25 | 746.11 | 421.87 | 373.69 |

### coPapersDBLP (n = 540,486, nnz = 30,491,458)

| phase | seq p=1 | pthreads p=1 | pthreads p=2 | pthreads p=4 | pthreads p=8 | openmp p=1 | openmp p=2 | openmp p=4 | openmp p=8 | cilk p=1 | cilk p=2 | cilk p=4 | cilk p=8 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| P | 206.73 | 177.65 | 101.15 | 78.37 | 78.72 | 196.63 | 120.91 | 84.61 | 80.29 | 168.84 | 97.52 | 77.72 | 76.47 |
| P/perplexity | 63.36 | 62.24 | 35.96 | 31.81 | 32.74 | 65.37 | 43.17 | 33.01 | 32.21 | 60.95 | 35.18 | 31.69 | 31.54 |
| P/symmetrize | 136.03 | 115.41 | 63.24 | 46.56 | 45.98 | 130.11 | 74.01 | 51.60 | 48.08 | 107.89 | 62.33 | 45.89 | 44.93 |
| attraction | 135.49 | 122.24 | 64.96 | 38.92 | 33.57 | 130.33 | 74.80 | 42.82 | 36.33 | 114.95 | 63.71 | 36.86 | 32.34 |
| centers_of_mass | 3.22 | 3.36 | 1.93 | 1.68 | 1.51 | 3.12 | 2.21 | 1.49 | 1.37 | 3.10 | 1.81 | 1.24 | 1.19 |
| gradient | 1.76 | 1.63 | 1.63 | 1.56 | 1.54 | 1.70 | 1.43 | 1.44 | 1.55 | 1.61 | 1.56 | 1.67 | 1.46 |
| tree_build | 41.41 | 41.16 | 29.38 | 21.10 | 16.87 | 38.45 | 27.38 | 17.93 | 16.90 | 38.97 | 23.40 | 17.09 | 15.09 |
| tree_build/bbox_morton | 8.24 | 7.61 | 4.15 | 2.58 | 1.89 | 7.39 | 4.52 | 2.52 | 1.82 | 8.00 | 4.33 | 2.67 | 1.87 |
| tree_build/sort | 20.52 | 19.88 | 15.90 | 11.49 | 9.46 | 18.43 | 12.89 | 9.15 | 9.03 | 18.33 | 11.09 | 8.83 | 8.62 |
| tree_build/topology | 12.65 | 13.66 | 8.50 | 6.99 | 5.40 | 12.62 | 9.28 | 6.11 | 4.91 | 12.64 | 7.86 | 5.51 | 4.53 |
| walk | 2515.11 | 2421.19 | 1243.48 | 668.20 | 562.50 | 2555.95 | 1298.41 | 675.68 | 579.25 | 2393.64 | 1238.95 | 628.15 | 542.32 |

## Leaf capacity m (openmp, all threads; min ms)

| graph | m | tree_build | centers_of_mass | walk | cells/point |
|---|---:|---:|---:|---:|---:|
| k49_norm_10NN | 1 | 10.39 | 0.36 | 39.51 | 485 |
| k49_norm_10NN | 2 | 8.55 | 0.27 | 42.03 | 468 |
| k49_norm_10NN | 4 | 2.84 | 0.20 | 32.13 | 439 |
| k49_norm_10NN | 8 | 3.23 | 0.16 | 30.77 | 403 |
| k49_norm_10NN | 16 | 2.36 | 0.10 | 28.28 | 357 |
| k49_norm_10NN | 32 | 2.19 | 0.08 | 30.45 | 315 |
| k49_norm_10NN | 64 | 2.18 | 0.07 | 41.76 | 267 |
| k49_norm_10NN | 128 | 2.03 | 0.06 | 57.83 | 225 |
| k49_norm_10NN | 256 | 1.93 | 0.08 | 116.59 | 170 |
| com-Amazon | 1 | 23.20 | 3.71 | 374.28 | 650 |
| com-Amazon | 2 | 16.97 | 2.41 | 362.41 | 633 |
| com-Amazon | 4 | 15.08 | 1.53 | 354.56 | 609 |
| com-Amazon | 8 | 11.92 | 0.90 | 340.49 | 573 |
| com-Amazon | 16 | 10.64 | 0.65 | 338.11 | 530 |
| com-Amazon | 32 | 9.55 | 0.46 | 361.46 | 481 |
| com-Amazon | 64 | 8.75 | 0.36 | 434.52 | 433 |
| com-Amazon | 128 | 20.69 | 0.33 | 699.10 | 381 |
| com-Amazon | 256 | 8.51 | 0.37 | 1018.36 | 336 |
| coPapersDBLP | 1 | 42.94 | 6.38 | 575.94 | 659 |
| coPapersDBLP | 2 | 33.90 | 4.86 | 579.74 | 647 |
| coPapersDBLP | 4 | 26.59 | 3.10 | 558.23 | 628 |
| coPapersDBLP | 8 | 18.67 | 2.10 | 555.71 | 599 |
| coPapersDBLP | 16 | 15.43 | 1.32 | 547.18 | 563 |
| coPapersDBLP | 32 | 13.65 | 0.90 | 591.12 | 518 |
| coPapersDBLP | 64 | 12.36 | 0.66 | 727.01 | 465 |
| coPapersDBLP | 128 | 11.90 | 0.53 | 993.96 | 424 |
| coPapersDBLP | 256 | 11.54 | 0.49 | 1878.73 | 360 |

## Opening angle theta (openmp, all threads)

| graph | theta | walk [ms] | cells/point | Frep error | Z error |
|---|---:|---:|---:|---:|---:|
| k49_norm_10NN | 0.1 | 356.33 | 3139 | 1.01e-04 | 6.74e-05 |
| k49_norm_10NN | 0.2 | 118.61 | 1341 | 9.99e-04 | 6.98e-04 |
| k49_norm_10NN | 0.3 | 62.76 | 759 | 2.63e-03 | 1.75e-03 |
| k49_norm_10NN | 0.4 | 39.82 | 499 | 5.42e-03 | 3.19e-03 |
| k49_norm_10NN | 0.5 | 28.25 | 357 | 9.12e-03 | 5.02e-03 |
| k49_norm_10NN | 0.6 | 21.10 | 271 | 1.37e-02 | 7.24e-03 |
| k49_norm_10NN | 0.8 | 13.58 | 173 | 2.72e-02 | 1.30e-02 |
| k49_norm_10NN | 1 | 9.92 | 124 | 4.62e-02 | 2.00e-02 |
| com-Amazon | 0.1 | 5379.93 | 6862 | 5.04e-05 | 8.11e-06 |
| com-Amazon | 0.2 | 1651.31 | 2360 | 9.14e-04 | 6.22e-04 |
| com-Amazon | 0.3 | 899.39 | 1228 | 2.40e-03 | 1.63e-03 |
| com-Amazon | 0.4 | 581.58 | 766 | 4.87e-03 | 3.05e-03 |
| com-Amazon | 0.5 | 357.14 | 530 | 8.13e-03 | 4.85e-03 |
| com-Amazon | 0.6 | 262.75 | 390 | 1.18e-02 | 7.03e-03 |
| com-Amazon | 0.8 | 168.26 | 240 | 2.35e-02 | 1.26e-02 |
| com-Amazon | 1 | 119.02 | 166 | 4.28e-02 | 1.95e-02 |
| coPapersDBLP | 0.1 | 9663.94 | 7643 | 1.96e-05 | 2.38e-06 |
| coPapersDBLP | 0.2 | 2809.39 | 2565 | 7.27e-04 | 4.76e-04 |
| coPapersDBLP | 0.3 | 1401.91 | 1319 | 1.75e-03 | 1.25e-03 |
| coPapersDBLP | 0.4 | 836.40 | 818 | 3.54e-03 | 2.31e-03 |
| coPapersDBLP | 0.5 | 556.07 | 563 | 5.58e-03 | 3.63e-03 |
| coPapersDBLP | 0.6 | 421.00 | 413 | 8.59e-03 | 5.21e-03 |
| coPapersDBLP | 0.8 | 248.55 | 254 | 2.01e-02 | 9.21e-03 |
| coPapersDBLP | 1 | 178.96 | 175 | 3.28e-02 | 1.39e-02 |

The reference is Barnes-Hut at theta = 0.1, so errors below ~1e-4 are not resolved.

## Direct O(n^2) vs Barnes-Hut (k49 subsets, openmp)

| threads | n | direct [ms] | BH: tree+com+walk [ms] | direct / BH |
|---:|---:|---:|---:|---:|
| 1 | 100 | 0.017 | 0.082 | 0.21 |
| 1 | 200 | 0.098 | 0.394 | 0.25 |
| 1 | 400 | 0.402 | 1.204 | 0.33 |
| 1 | 800 | 1.559 | 3.248 | 0.48 |
| 1 | 1600 | 6.369 | 7.806 | 0.82 |
| 1 | 3200 | 9.642 | 7.039 | 1.37 |
| 1 | 6400 | 41.040 | 16.050 | 2.56 |
| 1 | 12800 | 160.067 | 36.275 | 4.41 |
| 1 | 25600 | 647.195 | 81.677 | 7.92 |
| 1 | 38547 | 1455.658 | 124.358 | 11.71 |

p = 1: direct is faster up to n = 1600.

| 8 | 100 | 0.033 | 0.150 | 0.22 |
| 8 | 200 | 0.128 | 0.476 | 0.27 |
| 8 | 400 | 0.277 | 0.823 | 0.34 |
| 8 | 800 | 0.513 | 1.128 | 0.45 |
| 8 | 1600 | 1.838 | 2.653 | 0.69 |
| 8 | 3200 | 3.010 | 1.932 | 1.56 |
| 8 | 6400 | 10.409 | 4.111 | 2.53 |
| 8 | 12800 | 40.314 | 8.804 | 4.58 |
| 8 | 25600 | 154.570 | 18.992 | 8.14 |
| 8 | 38547 | 364.140 | 31.998 | 11.38 |

p = 8: direct is faster up to n = 1600.

Full k49 (n = 38,547), min ms:

| backend | threads | Barnes-Hut (tree+com+walk) | direct | direct / BH |
|---|---:|---:|---:|---:|
| cilk | 8 | 33.18 | 378.69 | 11.4 |
| openmp | 8 | 33.21 | 367.48 | 11.1 |
| pthreads | 8 | 34.03 | 379.20 | 11.1 |
| seq | 1 | 131.81 | 1620.49 | 12.3 |

