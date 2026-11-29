// options.cpp -- see options.hpp. Parsed with Boost.Program_options.
#include "core/options.hpp"

#include <boost/program_options.hpp>

#include <cstdio>
#include <cstdlib>
#include <iostream>

namespace tsne {
    Options parse_options(int argc, char **argv, const char *backend) {
        namespace po = boost::program_options;
        Options o;
        double theta = -1, u = -1;

        po::options_description desc(std::string("tsne (") + backend + ")  usage: " + argv[0] +
                                     " <graph> [options]\n\n"
                                     "  <graph> is a base path, e.g. data/k49_norm_10NN: reads\n"
                                     "  <graph>.mat, <graph>-Y0.mat and, if present, <graph>-ref.mat\n\n"
                                     "Options");
  // clang-format off
  desc.add_options()
    ("help,h", "this message")
    ("threads,t", po::value(&o.threads)->default_value(0),
        "worker threads (0: all hardware threads)")
    ("leaf,m", po::value(&o.leaf)->default_value(o.leaf), "quadtree leaf capacity m")
    ("theta", po::value(&theta), "Barnes-Hut opening angle (default: from -Y0.mat)")
    ("u", po::value(&u), "perplexity (default: from -Y0.mat)")
    ("reps,r", po::value(&o.reps)->default_value(o.reps), "timed repetitions of each phase")
    ("direct", po::bool_switch(&o.direct), "also compute the repulsion directly, O(n^2)")
    ("no-bh", po::bool_switch(&o.no_bh), "skip Barnes-Hut (use with --direct)")
    ("subset", po::value(&o.subset)->default_value(0),
        "repulsion only, on N of the points (evenly strided); 0: all")
    ("out,o", po::value(&o.out), "write beta, Fattr, Frep, grad, Z (MAT v7.3 / HDF5)")
    ("check", po::bool_switch(&o.check), "exit 1 if the errors against -ref.mat are too large")
    ("csv", po::value(&o.csv), "append raw timings (one row per phase and repetition)")
    ("count-visits", po::bool_switch(&o.count_visits),
        "count the cells each point visits in the walk")
    ("row-chunk", po::value(&o.row_chunk)->default_value(o.row_chunk),
        "nonzeros per work chunk in P and attraction")
    ("point-grain", po::value(&o.point_grain)->default_value(o.point_grain),
        "points per work block in the walk and the direct sum")
    ("quiet,q", po::bool_switch(&o.quiet), "only errors and the CSV");
  po::options_description hidden;
  hidden.add_options()("graph", po::value(&o.graph));
        // clang-format on
        po::options_description all;
        all.add(desc).add(hidden);
        po::positional_options_description pos;
        pos.add("graph", 1);

        po::variables_map vm;
        try {
            po::store(po::command_line_parser(argc, argv).options(all).positional(pos).run(), vm);
            po::notify(vm);
        } catch (const po::error &e) {
            std::cerr << argv[0] << ": " << e.what() << "\n\n" << desc << '\n';
            std::exit(2);
        }
        if (vm.count("help")) {
            std::cout << desc << '\n';
            std::exit(0);
        }
        auto die = [&](const char *msg) {
            std::cerr << argv[0] << ": " << msg << "\n\n" << desc << '\n';
            std::exit(2);
        };
        if (o.graph.empty()) die("missing <graph>");
        if (vm.count("theta")) o.theta = theta;
        if (vm.count("u")) o.u = u;
        if (o.reps < 1 || o.leaf < 1 || o.threads < 0 || o.row_chunk < 1 || o.point_grain < 1 ||
            o.subset < 0)
            die("reps, leaf, row-chunk, point-grain must be >= 1; threads, subset >= 0");
        if (o.theta && *o.theta < 0) die("theta must be >= 0");
        if (o.no_bh && !o.direct) die("--no-bh needs --direct");
        return o;
    }
} // namespace tsne
