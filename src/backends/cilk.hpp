// cilk.hpp -- the OpenCilk backend.
//
// Every phase is a cilk_for over independent pieces (row chunks of equal
// nonzero count, blocks of Morton-ordered points, blocks of the generic
// algorithms) with grainsize 1: the pieces are already sized, and the
// work-stealing scheduler balances them. cilk_for splits the range by
// recursive halving, so a worker that steals takes half of the remaining
// work of another, which suits pieces of unequal cost.
//
// Z is not a reducer: deterministic_sum gives the same bits for any number
// of workers. The number of workers is read by the runtime from CILK_NWORKERS
// at startup; --threads P re-executes the program with CILK_NWORKERS=P.
#pragma once

#include <cilk/cilk.h>
#include <cilk/cilk_api.h>

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <span>
#include <string>

#include "core/driver.hpp"  // the backend interface and its types

namespace tsne {
    struct OpenCilk {
        static constexpr const char *name = "cilk";

        explicit OpenCilk(int /*threads: see main*/) {
        }

        [[nodiscard]] int workers() const { return __cilkrts_get_nworkers(); }

        template<class F>
        void for_blocks(std::int64_t nb, F &&f) {
#pragma cilk grainsize 1
            cilk_for(std::int64_t b = 0;
            b < nb;
            ++b) f(b);
        }

        void perplexity(const Csr &W, const kernels::PerplexityParams &p, std::span<double> pcond,
                        std::span<double> beta, std::span<const index_t> chunks) {
            const auto nc = static_cast<std::int64_t>(chunks.size()) - 1;
#pragma cilk grainsize 1
            cilk_for(std::int64_t c = 0;
            c < nc;
            ++c)
            kernels::perplexity_rows(W, p, pcond, beta, chunks[c], chunks[c + 1]);
        }

        void symmetrize(const Csr &W, std::span<const double> pcond,
                        std::span<const double> beta, std::span<double> P,
                        std::span<const index_t> chunks) {
            const auto nc = static_cast<std::int64_t>(chunks.size()) - 1;
#pragma cilk grainsize 1
            cilk_for(std::int64_t c = 0;
            c < nc;
            ++c)
            kernels::symmetrize_rows(W, pcond, beta, P, chunks[c], chunks[c + 1]);
        }

        void attraction(const Csr &W, std::span<const double> P, std::span<const double> Y,
                        std::span<double> F, std::span<const index_t> chunks) {
            const auto nc = static_cast<std::int64_t>(chunks.size()) - 1;
#pragma cilk grainsize 1
            cilk_for(std::int64_t c = 0;
            c < nc;
            ++c)
            kernels::attraction_rows(W, P, Y, F, chunks[c], chunks[c + 1]);
        }

        void repulsion_bh(const QuadTree &T, double theta, std::span<double> F, std::span<double> z,
                          std::span<std::int32_t> visits, std::int64_t grain) {
            const std::int64_t n = T.npoints();
            const std::int64_t nb = par::num_blocks(n, grain);
#pragma cilk grainsize 1
            cilk_for(std::int64_t b = 0;
            b < nb;
            ++b)
            bh_walk_points(T, theta, F, z, visits, static_cast<index_t>(b * grain),
                           static_cast<index_t>(std::min(n, (b + 1) * grain)));
        }

        void repulsion_direct(std::span<const double> x, std::span<const double> y,
                              std::span<double> F, std::span<double> z, std::int64_t grain) {
            const auto n = static_cast<std::int64_t>(x.size());
            const std::int64_t nb = par::num_blocks(n, grain);
#pragma cilk grainsize 1
            cilk_for(std::int64_t b = 0;
            b < nb;
            ++b)
            kernels::direct_rows(x, y, F, z, static_cast<index_t>(b * grain),
                                 static_cast<index_t>(std::min(n, (b + 1) * grain)));
        }
    };
} // namespace tsne
