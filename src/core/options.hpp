// options.hpp -- command line of the tsne_<backend> programs.
#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace tsne {
    struct Options {
        std::string graph; // base path, e.g. data/k49_norm_10NN
        int threads = 0; // 0: all hardware threads
        int leaf = 16; // quadtree leaf capacity m (see results/leaf)
        std::optional<double> theta; // default: from <graph>-Y0.mat
        std::optional<double> u; // default: from <graph>-Y0.mat
        int reps = 3; // timed repetitions of every phase
        bool direct = false; // also the O(n^2) repulsion
        bool no_bh = false; // skip Barnes-Hut (with --direct: direct only)
        std::int64_t subset = 0; // >0: repulsion only, on this many of the points
        std::string out; // write results here (.h5 / .mat)
        bool check = false; // fail (exit 1) if errors vs reference are large
        std::string csv; // append raw timings here
        bool count_visits = false; // cells touched per point in the walk
        std::int64_t row_chunk = 4096; // nonzeros per chunk (P, attraction)
        std::int64_t point_grain = 128; // points per block (walk, direct)
        bool quiet = false;
    };

    // Parses argv; prints usage and exits on --help or on errors.
    Options parse_options(int argc, char **argv, const char *backend);
} // namespace tsne
