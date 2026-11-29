#!/usr/bin/env bash
# Run every measurement of the report and save the raw data.
#
#   scripts/bench.sh [BUILD_DIR] [OUT_DIR]
#     BUILD_DIR  default build/release
#     OUT_DIR    default results/<hostname>
#
# Environment: DATA_DIR (data), REPS (5), THREADS ("1 2 4 ... nproc"),
#              GRAPHS (the three graphs), ONLY (space-separated subset of:
#              outputs scaling leaf theta crossover grain).
#
# Writes in OUT_DIR:
#   machine.txt     processor, cores, memory, compilers, flags
#   scaling.csv     every phase vs threads, every backend and graph
#   leaf.csv        tree/walk time and cells per point vs leaf capacity m
#   theta.csv       walk time and error vs theta
#   crossover.csv   direct O(n^2) vs Barnes-Hut on subsets of k49
#   grain.csv       walk / attraction time vs work-piece size (scheduling)
#   agree.txt       tsne_compare of every backend against seq
# and results/out/<graph>.h5 (beta, Fattr, Frep, grad, Z; MAT v7.3).
# All CSVs: graph,backend,threads,n,nnz,leaf,theta,point_grain,row_chunk,
#           metric,rep,value.
set -euo pipefail

BUILD=${1:-build/release}
BIN=$BUILD/bin
OUT=${2:-results/$(hostname -s)}
DATA=${DATA_DIR:-data}
REPS=${REPS:-5}
NPROC=$(nproc)
if [ -z "${THREADS:-}" ]; then
  THREADS=""
  for ((p = 1; p < NPROC; p *= 2)); do THREADS+="$p "; done
  THREADS+="$NPROC"
fi
GRAPHS=${GRAPHS:-"k49_norm_10NN com-Amazon coPapersDBLP"}
ONLY=${ONLY:-"outputs scaling leaf theta crossover grain"}
BACKENDS="pthreads openmp"
[ -x "$BIN/tsne_cilk" ] && BACKENDS+=" cilk"

want() { [[ " $ONLY " == *" $1 "* ]]; }
say() { printf '\033[1;34m==> %s\033[0m\n' "$*"; }
run() {  # backend threads graph [args...]
  local b=$1 p=$2 g=$3
  shift 3
  CILK_NWORKERS=$p "$BIN/tsne_$b" "$DATA/$g" --threads "$p" --quiet "$@"
}

mkdir -p "$OUT" results/out
# Bind OpenMP threads to physical cores. Not OMP_PLACES=threads: Linux numbers
# hyperthread siblings far apart (here CPUs 0 and 4 are both core 0), so
# "threads" + "close" put threads 0 and 1 on ONE core and p=2 ran at ~1.15x.
export OMP_PROC_BIND=${OMP_PROC_BIND:-close} OMP_PLACES=${OMP_PLACES:-cores}

{
  echo "date: $(date -Is)"
  echo "host: $(hostname)"
  lscpu | grep -E 'Model name|^CPU\(s\)|Thread\(s\) per core|Core\(s\) per socket|Socket\(s\)|MHz|L[123]'
  free -h | head -2
  uname -srm
  echo
  grep -E 'CMAKE_(CXX_COMPILER|BUILD_TYPE|LINKER_TYPE)|TSNE_(NATIVE|STRICT_FP|CILK_CXX)' \
    "$BUILD/CMakeCache.txt" || true
  for c in $(grep -E '^(CMAKE_CXX_COMPILER|TSNE_CILK_CXX):' "$BUILD/CMakeCache.txt" | cut -d= -f2); do
    "$c" --version | head -1
  done
  echo
  echo "compile command (tsne_openmp):"
  grep -m1 -o '"command": "[^"]*openmp.cpp[^"]*"' "$BUILD/compile_commands.json" || true
} > "$OUT/machine.txt"
cat "$OUT/machine.txt"

if want outputs; then
  say "outputs: every backend, compared bit for bit with seq"
  : > "$OUT/agree.txt"
  tmp=$(mktemp -d)
  for g in $GRAPHS; do
    run seq 1 "$g" --reps 1 --check --out "results/out/$g.h5"
    for b in $BACKENDS; do
      run "$b" "$NPROC" "$g" --reps 1 --check --out "$tmp/$g-$b.h5"
      { echo "== $g: seq vs $b ($NPROC threads)"; "$BIN/tsne_compare" "results/out/$g.h5" "$tmp/$g-$b.h5"; } \
        >> "$OUT/agree.txt"
    done
  done
  rm -rf "$tmp"
  cat "$OUT/agree.txt"
fi

if want scaling; then
  say "scaling: threads $THREADS, reps $REPS"
  rm -f "$OUT/scaling.csv"
  for g in $GRAPHS; do
    run seq 1 "$g" --reps "$REPS" --csv "$OUT/scaling.csv"
    for b in $BACKENDS; do
      for p in $THREADS; do
        echo "  $g $b p=$p"
        run "$b" "$p" "$g" --reps "$REPS" --csv "$OUT/scaling.csv"
      done
    done
  done
fi

if want leaf; then
  say "leaf capacity m"
  rm -f "$OUT/leaf.csv"
  for g in $GRAPHS; do
    for m in 1 2 4 8 16 32 64 128 256; do
      run openmp "$NPROC" "$g" --reps "$REPS" --leaf "$m" --count-visits --csv "$OUT/leaf.csv"
      run seq 1 "$g" --reps 2 --leaf "$m" --csv "$OUT/leaf.csv"
    done
  done
fi

if want theta; then
  say "opening angle theta"
  rm -f "$OUT/theta.csv"
  for g in $GRAPHS; do
    for t in 0.1 0.2 0.3 0.4 0.5 0.6 0.8 1.0; do
      run openmp "$NPROC" "$g" --reps "$REPS" --theta "$t" --count-visits --csv "$OUT/theta.csv"
    done
  done
fi

if want crossover; then
  say "direct vs Barnes-Hut on subsets of k49_norm_10NN"
  rm -f "$OUT/crossover.csv"
  for N in 100 200 400 800 1600 3200 6400 12800 25600 38547; do
    for p in 1 "$NPROC"; do
      run openmp "$p" k49_norm_10NN --reps "$REPS" --subset "$N" --direct --csv "$OUT/crossover.csv"
    done
  done
  # The full problem with the direct repulsion, for the report's speedup.
  for b in seq $BACKENDS; do
    p=$NPROC; [ "$b" = seq ] && p=1
    run "$b" "$p" k49_norm_10NN --reps 3 --direct --csv "$OUT/crossover.csv"
  done
fi

if want grain; then
  say "work-piece size (scheduling granularity)"
  rm -f "$OUT/grain.csv"
  for g in com-Amazon coPapersDBLP; do
    for b in $BACKENDS; do
      for G in 1 4 16 64 256 1024 4096 16384; do
        run "$b" "$NPROC" "$g" --reps "$REPS" --point-grain "$G" --csv "$OUT/grain.csv"
      done
      for K in 64 256 1024 4096 16384 65536 262144 1048576; do
        run "$b" "$NPROC" "$g" --reps "$REPS" --row-chunk "$K" --csv "$OUT/grain.csv"
      done
    done
  done
fi

say "done: $OUT"
