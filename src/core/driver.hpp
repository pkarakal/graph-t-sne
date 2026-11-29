// driver.hpp -- the program, written once over a backend.
//
// A backend is an Executor (see par_algorithms.hpp) that also implements the
// phase loops in its own programming model:
//
//   static constexpr const char* name;
//   explicit Backend(int threads);                 // 0: all hardware threads
//   int  workers() const;
//   template <class F> void for_blocks(std::int64_t nb, F&& f);
//   void perplexity(const Csr& W, const kernels::PerplexityParams&,
//                   std::span<double> pcond, std::span<double> beta,
//                   std::span<const index_t> chunks);
//   void symmetrize(const Csr& W, std::span<const double> pcond,
//                   std::span<const double> beta, std::span<double> P,
//                   std::span<const index_t> chunks);
//   void attraction(const Csr& W, std::span<const double> P,
//                   std::span<const double> Y, std::span<double> F,
//                   std::span<const index_t> chunks);
//   void repulsion_bh(const QuadTree&, double theta, std::span<double> F,
//                     std::span<double> z, std::span<std::int32_t> visits,
//                     std::int64_t grain);
//   void repulsion_direct(std::span<const double> x, std::span<const double> y,
//                         std::span<double> F, std::span<double> z,
//                         std::int64_t grain);
//
// The quadtree build and the centers of mass are generic algorithms over the
// backend's for_blocks.
#pragma once

#include <algorithm>
#include <cinttypes>
#include <cmath>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <map>
#include <span>
#include <string>
#include <vector>

#include "core/io.hpp"
#include "core/kernels.hpp"
#include "core/options.hpp"
#include "core/par_algorithms.hpp"
#include "core/quadtree.hpp"
#include "core/report.hpp"
#include "core/timer.hpp"
#include "core/types.hpp"

namespace tsne {
    // Error limits for --check. beta and Fattr: the bisection tolerance for
    // weighted graphs, round-off for unweighted ones. Frep and Z: Barnes-Hut at
    // theta = 0.5 against the near-exact reference (theta = 0.1).
    struct CheckLimits {
        double beta = 1e-3, fattr = 1e-3, frep = 5e-2, z = 5e-2;
    };

    namespace detail {
        inline void scale_forces(auto &ex, std::span<double> F, double s) {
            par::for_range(ex, static_cast<std::int64_t>(F.size()), 1 << 15,
                           [&](std::int64_t lo, std::int64_t hi) {
                               for (std::int64_t k = lo; k < hi; ++k) F[k] *= s;
                           });
        }

        inline std::string graph_name(const std::string &base) {
            return std::filesystem::path(base).filename().string();
        }
    } // namespace detail

    template<class Backend>
    int run(int argc, char **argv) try {
        const Options opt = parse_options(argc, argv, Backend::name);
        Backend be(opt.threads);
        const bool talk = !opt.quiet;

        // ---- input (not timed, not parallel) -----------------------------------
        Timer io_timer;
        State st = io::read_state(opt.graph);
        const double theta = opt.theta.value_or(st.theta);
        const double u = opt.u.value_or(st.u);
        // --subset N: repulsion only, on min(N, n) evenly strided points.
        const bool subset = opt.subset > 0;
        const bool full = !subset;

        Graph g;
        if (full) {
            g = io::read_graph(opt.graph);
            if (g.W.n != st.n) throw std::runtime_error("graph and Y0 sizes differ");
            for (index_t i = 0; i < g.W.n; ++i)
                if (!std::is_sorted(g.W.col.begin() + g.W.rowptr[i], g.W.col.begin() + g.W.rowptr[i + 1]))
                    throw std::runtime_error("row indices are not sorted within a column");
        } else {
            // Evenly strided sample of the points, for the direct-vs-BH crossover.
            const std::int64_t m = std::min<std::int64_t>(opt.subset, st.n);
            std::vector<double> Ys(static_cast<std::size_t>(2 * m));
            for (std::int64_t k = 0; k < m; ++k) {
                const std::int64_t i = k * st.n / m;
                Ys[xy(k)] = st.Y[xy(i)];
                Ys[xy(k) + 1] = st.Y[xy(i) + 1];
            }
            st.Y = std::move(Ys);
            st.n = static_cast<index_t>(m);
        }
        const index_t n = st.n;
        const double t_io = io_timer.lap();

        if (talk) {
            std::printf("%s: n = %d", detail::graph_name(opt.graph).c_str(), n);
            if (full) std::printf(", nnz = %" PRId64, static_cast<std::int64_t>(g.W.nnz()));
            std::printf("  [backend %s, %d workers, m = %d, theta = %g, u = %g; read in %.2f s]\n",
                        Backend::name, be.workers(), opt.leaf, theta, u, t_io);
        }

        // ---- work arrays --------------------------------------------------------
        Results res;
        const auto n2 = 2 * static_cast<std::size_t>(n);
        res.beta.assign(static_cast<std::size_t>(n), 0.0);
        res.Fattr.assign(n2, 0.0);
        res.Frep.assign(n2, 0.0);
        res.grad.assign(n2, 0.0);
        std::vector<double> pcond, P;
        std::vector<double> z(static_cast<std::size_t>(n), 0.0);
        std::vector<std::int32_t> visits(opt.count_visits ? static_cast<std::size_t>(n) : 0);
        std::vector<double> Fdir, xsoa, ysoa;
        double Zdir = 0;
        if (full) {
            pcond.resize(static_cast<std::size_t>(g.W.nnz()));
            P.resize(static_cast<std::size_t>(g.W.nnz()));
        }
        if (opt.direct) {
            Fdir.assign(n2, 0.0);
            xsoa.resize(static_cast<std::size_t>(n));
            ysoa.resize(static_cast<std::size_t>(n));
            for (index_t i = 0; i < n; ++i) {
                xsoa[i] = st.Y[xy(i)];
                ysoa[i] = st.Y[xy(i) + 1];
            }
        }
        QuadTree tree;
        PhaseTimes times;
        const kernels::PerplexityParams pp{.u = u};

        // ---- the timed phases ----------------------------------------------------
        for (int rep = 0; rep < opt.reps; ++rep) {
            Timer t;
            if (full) {
                const auto chunks = kernels::balanced_row_chunks(g.W, opt.row_chunk);
                be.perplexity(g.W, pp, pcond, res.beta, chunks);
                const double t_perp = t.peek();
                be.symmetrize(g.W, pcond, res.beta, P, chunks);
                const double t_p = t.lap();
                times.add("P", t_p);
                times.add("P/perplexity", t_perp);
                times.add("P/symmetrize", t_p - t_perp);
                be.attraction(g.W, P, st.Y, res.Fattr, chunks);
                times.add("attraction", t.lap());
            }
            if (!opt.no_bh) {
                t.lap();
                TreeBuildTimes tb;
                build_tree(be, st.Y, opt.leaf, tree, &tb);
                const double t_build = t.lap();
                times.add("tree_build", t_build);
                times.add("tree_build/bbox_morton", tb.bbox_morton);
                times.add("tree_build/sort", tb.sort);
                times.add("tree_build/topology", tb.topology);
                centers_of_mass(be, tree);
                times.add("centers_of_mass", t.lap());
                be.repulsion_bh(tree, theta, res.Frep, z, visits, opt.point_grain);
                res.Z = par::deterministic_sum(be, z);
                detail::scale_forces(be, res.Frep, 1.0 / res.Z);
                times.add("walk", t.lap());
            }
            if (full && !opt.no_bh) {
                par::for_range(be, static_cast<std::int64_t>(n2), 1 << 15,
                               [&](std::int64_t lo, std::int64_t hi) {
                                   for (std::int64_t k = lo; k < hi; ++k)
                                       res.grad[k] = 4.0 * (res.Fattr[k] - res.Frep[k]);
                               });
                times.add("gradient", t.lap());
            }
            if (opt.direct) {
                t.lap();
                be.repulsion_direct(xsoa, ysoa, Fdir, z, opt.point_grain);
                Zdir = par::deterministic_sum(be, z);
                detail::scale_forces(be, Fdir, 1.0 / Zdir);
                times.add("direct", t.lap());
            }
        }

        // ---- report ---------------------------------------------------------------
        if (talk) {
            times.print(stdout);
            if (!opt.no_bh)
                std::printf("  tree: %zu cells, depth %d, %zu leaves\n", tree.nodes.size(), tree.depth(),
                            static_cast<std::size_t>(std::count_if(
                                tree.nodes.begin(), tree.nodes.end(),
                                [](const Node &nd) { return nd.nchild == 0; })));
        }
        PhaseTimes metrics = times; // phases, then the metrics below (for the CSV)
        if (opt.count_visits && !visits.empty()) {
            std::int64_t sum = 0;
            std::int32_t mx = 0;
            for (auto v: visits) {
                sum += v;
                mx = std::max(mx, v);
            }
            const double mean = static_cast<double>(sum) / n;
            metrics.add("cells_per_point", mean);
            metrics.add("cells_per_point_max", mx);
            if (talk) std::printf("  walk: %.1f cells per point on average, %d at most\n", mean, mx);
        }

        bool ok = true;
        if (full && io::reference_exists(opt.graph)) {
            const Reference ref = io::read_reference(opt.graph);
            const CheckLimits lim;
            auto line = [&](const char *what, const char *metric, double err, double limit) {
                metrics.add(metric, err);
                const bool pass = err <= limit;
                if (talk || !pass)
                    std::printf("  %-28s %10.3e  %s\n", what, err, pass ? "ok" : "FAIL");
                return pass;
            };
            if (talk) std::printf("  errors against the reference:\n");
            ok &= line("beta   max |x - ref|", "err_beta", max_abs_error(res.beta, ref.beta), lim.beta);
            ok &= line("Fattr  max|x-ref|/max|ref|", "err_fattr", max_rel_error(res.Fattr, ref.Fattr), lim.fattr);
            if (!opt.no_bh) {
                ok &= line("Frep   max|x-ref|/max|ref|", "err_frep", max_rel_error(res.Frep, ref.Frep), lim.frep);
                ok &= line("Z      |Z - ref| / ref", "err_z", std::abs(res.Z - ref.Z) / ref.Z, lim.z);
            }
            if (opt.direct) {
                ok &= line("Frep (direct)", "err_frep_direct", max_rel_error(Fdir, ref.Frep), lim.frep);
                ok &= line("Z (direct)", "err_z_direct", std::abs(Zdir - ref.Z) / ref.Z, lim.z);
            }
        }
        if (talk && !opt.no_bh) std::printf("  Z = %.12g\n", res.Z);
        if (talk && opt.direct) std::printf("  Z (direct) = %.12g\n", Zdir);

        if (!opt.out.empty()) {
            if (opt.no_bh) {
                // direct only: save the direct repulsion as Frep
                res.Frep = Fdir;
                res.Z = Zdir;
            }
            io::write_results(opt.out, res,
                              {
                                  {"backend", Backend::name},
                                  {"threads", std::to_string(be.workers())},
                                  {"leaf", std::to_string(opt.leaf)},
                                  {"theta", std::to_string(theta)},
                                  {"u", std::to_string(u)},
                                  {"graph", detail::graph_name(opt.graph)}
                              });
        }
        if (!opt.csv.empty())
            append_csv(opt.csv,
                       RunInfo{
                           .graph = detail::graph_name(opt.graph),
                           .backend = Backend::name,
                           .threads = be.workers(),
                           .n = n,
                           .nnz = full ? g.W.nnz() : 0,
                           .leaf = opt.leaf,
                           .theta = theta,
                           .point_grain = opt.point_grain,
                           .row_chunk = opt.row_chunk
                       },
                       metrics);
        return (opt.check && !ok) ? 1 : 0;
    } catch (const std::exception &e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 1;
    }
} // namespace tsne
