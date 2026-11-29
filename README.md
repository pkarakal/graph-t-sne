# One t-SNE gradient on large graphs: Pthreads, OpenMP, OpenCilk

PDS 2026, Homework 1. For a graph with affinities `W` and an embedding `Y0`,
the programs compute

1. `P`: a local `beta_i` per node by bisection to perplexity `min(u, d_i)`,
   then `p_ij = (p_j|i + p_i|j) / 2n`;
2. the attraction `F_attr = (D - A) Y^T`, a sparse x dense product with
   `A_ij = p_ij / (1 + |y_i - y_j|^2)` computed on the fly;
3. the repulsion `F_rep` and `Z` with an adaptive quadtree and Barnes–Hut
   (cell diagonal / distance < theta);
4. the gradient `4 (F_attr - F_rep)`.

There are four programs: `tsne_seq`, `tsne_pthreads`, `tsne_openmp` and
`tsne_cilk`. They produce **bit-identical** results for any number of
threads (`tsne_compare` checks this), and they match the reference files:

| graph | beta | F_attr | F_rep (theta 0.5) | Z |
|---|---|---|---|---|
| k49_norm_10NN | 1.2e-4 (abs) | 1.3e-5 | 9.1e-3 | 5.0e-3 |
| com-Amazon | 0 | 2.3e-15 | 8.1e-3 | 4.8e-3 |
| coPapersDBLP | 0 | 1.9e-15 | 5.6e-3 | 3.6e-3 |

Errors are `max|x - ref| / max|ref|` (beta: `max|x - ref|`); Z is relative.

## Build

Requirements: CMake >= 3.29, Ninja, clang (or gcc) with OpenMP (libomp),
mold or lld, HDF5 (C library), Boost (program_options, unit_test_framework),
and OpenCilk 3.0 for the Cilk backend.

```sh
# Fedora
sudo dnf install cmake ninja-build clang mold lld libomp-devel hdf5-devel boost-devel
# Ubuntu 24.04
sudo apt install cmake ninja-build clang mold lld libomp-dev libhdf5-dev \
                 libboost-program-options-dev libboost-test-dev

scripts/install-opencilk.sh            # -> ~/.local/opt/opencilk-3.0.0, no root needed
ln -s ../graph-t-sne-template/data data   # or copy the homework's data/ here

cmake --preset release                 # clang + mold, -O3 -march=native
cmake --build --preset release         # -> build/release/bin/tsne_{seq,pthreads,openmp,cilk}
```

The `.mat` files are MATLAB v7.3, which is HDF5, so they are read with the
HDF5 library directly and matio is not needed. A single CMake build can use
only one C++ compiler, so `tsne_cilk` comes from a nested build of the same
tree with OpenCilk's clang (`ExternalProject`). CMake looks for OpenCilk in
`~/.local/opt/opencilk-3.0.0` and `/opt/opencilk-3.0.0`; anywhere else, set
`-DTSNE_OPENCILK_ROOT=...`.

| preset | what |
|---|---|
| `release` | clang + mold, Release; all four backends |
| `release-lld` | the same with lld |
| `gcc` | gcc + mold, for comparison |
| `debug` | ASan + UBSan |
| `tsan` | ThreadSanitizer (seq and Pthreads; libomp is not TSan-instrumented) |

Options: `TSNE_NATIVE` (`-march=native`, ON), `TSNE_STRICT_FP`
(`-ffp-contract=off`, ON: the system clang and OpenCilk's clang then round the
same way, so the cilk results match the others bit for bit), `TSNE_CILKSAN`
(also build `tsne_cilksan`, OFF), `TSNE_CLANG_TIDY` (run clang-tidy with
`.clang-tidy` alongside the compiler, OFF; findings are errors).

## Run

```text
build/release/bin/tsne_openmp data/k49_norm_10NN --threads 8 --check --out k49.h5

k49_norm_10NN: n = 38547, nnz = 618158  [backend openmp, 8 workers, m = 16, theta = 0.5, u = 10]
  phase                      min [ms]  median [ms]
  P                            47.387       48.605
    perplexity                 41.359       42.297
    symmetrize                  6.028        6.308
  attraction                    0.927        0.961
  tree_build                    2.697        3.332
  ...
  errors against the reference:
  beta   max |x - ref|          1.221e-04  ok
  ...
```

Main options (`--help` lists them all):

- `--threads P`: number of threads. For Cilk, the program re-executes itself
  with `CILK_NWORKERS=P`, because the runtime reads it before `main`.
- `--leaf M`: leaf capacity of the quadtree (default 16, see results).
- `--theta T`, `--u U`: by default these come from `-Y0.mat`.
- `--reps R`: timed repetitions; the table shows min and median.
- `--direct`: also compute the O(n²) repulsion; `--no-bh` skips Barnes–Hut.
- `--subset N`: repulsion only, on N evenly strided points (direct vs BH
  crossover).
- `--count-visits`: cells visited per point in the walk.
- `--row-chunk K`, `--point-grain G`: size of the work pieces (scheduling).
- `--csv FILE`: append raw timings and metrics.
- `--out FILE`: write `beta`, `Fattr`, `Frep`, `grad`, `Z`, laid out like the
  reference files (MAT v7.3, so MATLAB `load`, matio and h5py all read it).
- `--check`: exit 1 if the errors against `-ref.mat` exceed the limits.

`tsne_compare a.h5 b.h5 [--tol T]` reports whether two result files are
bit-identical.

## Tests

```sh
ctest --preset release -L unit     # Boost.Test on synthetic graphs, every backend
ctest --preset release -L data     # k49 and com-Amazon: --check, and bit-identical to seq
ctest --preset release -L large    # coPapersDBLP
ctest --preset release -L race     # Cilksan (configure with -DTSNE_CILKSAN=ON)
```

The unit tests cover:
- work splitting;
- perplexity rows: target entropy, uniform rows, unreachable targets;
- symmetry of P and that it sums to 1;
- attraction against a naive sum;
- radix sort, scan, and the deterministic sum;
- quadtree invariants: partition, levels, leaf sizes, centers of mass;
- Barnes–Hut at theta = 0 equal to the direct sum, accuracy at theta = 0.5,
  coincident points;
- bit-identical results across backends.

CI (`.github/workflows/ci.yml`) runs these on Ubuntu 24.04 with clang+mold
(all four backends and Cilksan), clang+lld and gcc, and runs the unit tests
under ASan/UBSan and TSan. A separate job builds with `TSNE_CLANG_TIDY=ON`. If this repository does not contain `data/`, CI
fetches it from the homework template.

## Measurements

```sh
scripts/bench.sh build/release results/$(hostname -s)   # ~20 min on 4 cores
python3 scripts/plot.py results/$(hostname -s)           # figures/ and summary.md
```

`bench.sh` records the machine (`machine.txt`) and writes one CSV per
experiment. The rows are `graph,backend,threads,n,nnz,leaf,theta,point_grain,
row_chunk,metric,rep,value`:

| file | what |
|---|---|
| `scaling.csv` | every phase vs threads, every backend and graph |
| `leaf.csv` | tree, centers of mass and walk time, cells per point, vs m |
| `theta.csv` | walk time and error vs theta |
| `crossover.csv` | direct O(n²) vs Barnes–Hut on k49 subsets, and on full k49 |
| `grain.csv` | walk and attraction time vs size of the work pieces |
| `agree.txt` | every backend compared with seq |

`results/out/<graph>.h5` holds beta, F_attr, F_rep, grad and Z for each
graph.

## How it works

Source layout: `src/core` holds what all backends share. `src/backends`
holds one header per programming model and its `main`. `tests/` holds the
unit tests.

**Work pieces, not threads.** Every phase is split into independent pieces
that each write only their own outputs: rows in chunks of about equal
nonzero count, or points in blocks. The pieces are handed out dynamically.
In Pthreads, a persistent pool claims pieces from an atomic counter
(`backends/thread_pool.hpp`). In OpenMP this is `parallel for
schedule(dynamic, 1)`, and in Cilk it is `cilk_for` with `grainsize 1`.
There are no locks or atomics on data. The per-item kernels are in
`core/kernels.hpp` and `core/quadtree.hpp`.

**Determinism.** Each output element is computed by one piece, in a fixed
order. Z is summed by `deterministic_sum`: blocks of a fixed size, then the
block sums in order, with no reduction clause or reducer. So every backend
and thread count gives the same bits.

**P.** Bisection on `beta` per row: doubling, then halving. It works on
`log(w/w_max)` and needs one `exp` per nonzero per step. Rows with
`d_i <= u` or equal weights are uniform, with `beta = 0`. For the
symmetrization, the mirror entry `(j,i)` is found by binary search in the
sorted row j. When row j is uniform its value is just `1/d_j`, and no
search is needed. This is always the case in unweighted graphs, and it
made P 2.5x faster on coPapersDBLP.

**Attraction.** CSR rows over W's pattern with P's values. Per nonzero, it
streams a 4-byte column index and an 8-byte value and gathers 16 bytes of
`y_j`. The chunks hold equal numbers of nonzeros, so a node of degree 3,299
is one piece among many.

**Quadtree.** The tree is adaptive, with leaf capacity m. It is built in
these steps, each one parallel:
1. bounding square;
2. 42-bit Morton code per point;
3. LSD radix sort, 11 bits per pass, with per-block histograms and a stable
   scatter;
4. topology, one level at a time: each cell with more than m points finds
   its quadrants by binary search in its code range, a scan of the child
   counts places the next level, and then the children are written.

The cells are stored level by level, so each cell is a contiguous range of
the sorted points. Points that share a code are left in one leaf at depth
21. Centers of mass are computed bottom-up, one parallel loop per level.

**Walk.** One depth-first walk per point, in Morton order, so neighboring
points visit almost the same cells and these stay in cache. A cell that
contains the point itself is always opened. In a leaf, the point skips
itself by index, so coincident points still add 1 each to Z.
