// compare.cpp -- do two result files agree?
//
//   tsne_compare a.h5 b.h5 [--tol T]
//
// Prints, for beta, Fattr, Frep, grad and Z, whether they are bit-identical
// and otherwise the largest relative difference max|a-b| / max|a|. Exits 0
// if every difference is <= T (default 0: bit-identical), 1 otherwise.
#include <boost/program_options.hpp>

#include <cstdio>
#include <cstring>
#include <iostream>
#include <span>
#include <string>
#include <vector>

#include "core/io.hpp"
#include "core/report.hpp"

int main(int argc, char **argv) try {
    namespace po = boost::program_options;
    std::string a, b;
    double tol = 0;
    po::options_description desc("usage: tsne_compare <a.h5> <b.h5> [options]\n\nOptions");
    desc.add_options()("help,h", "this message")(
        "tol", po::value(&tol)->default_value(0.0),
        "largest relative difference accepted (0: bit-identical)");
    po::options_description hidden;
    hidden.add_options()("a", po::value(&a)->required())("b", po::value(&b)->required());
    po::options_description all;
    all.add(desc).add(hidden);
    po::positional_options_description pos;
    pos.add("a", 1).add("b", 1);
    po::variables_map vm;
    po::store(po::command_line_parser(argc, argv).options(all).positional(pos).run(), vm);
    if (vm.count("help")) {
        std::cout << desc << '\n';
        return 0;
    }
    po::notify(vm);

    const tsne::Results ra = tsne::io::read_results(a), rb = tsne::io::read_results(b);
    bool ok = true;
    auto cmp = [&](const char *name, std::span<const double> x, std::span<const double> y) {
        if (x.size() != y.size()) {
            std::printf("%-6s size differs (%zu vs %zu)\n", name, x.size(), y.size());
            ok = false;
            return;
        }
        const bool same = std::memcmp(x.data(), y.data(), x.size() * sizeof(double)) == 0;
        const double d = same ? 0.0 : tsne::max_rel_error(y, x);
        const bool pass = d <= tol;
        ok &= pass;
        std::printf("%-6s %s  max rel diff %.3e  %s\n", name, same ? "bit-identical" : "differs      ",
                    d, pass ? "ok" : "FAIL");
    };
    cmp("beta", ra.beta, rb.beta);
    cmp("Fattr", ra.Fattr, rb.Fattr);
    cmp("Frep", ra.Frep, rb.Frep);
    cmp("grad", ra.grad, rb.grad);
    cmp("Z", std::span<const double>(&ra.Z, 1), std::span<const double>(&rb.Z, 1));
    return ok ? 0 : 1;
} catch (const std::exception &e) {
    std::fprintf(stderr, "tsne_compare: %s\n", e.what());
    return 2;
}
