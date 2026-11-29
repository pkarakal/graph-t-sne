// pthreads.hpp -- the Pthreads backend.
//
// A persistent team of threads (thread_pool.hpp) runs every parallel loop.
// Work is split into independent pieces sized for balance, not into one
// piece per thread, and the threads claim pieces from a shared atomic
// counter:
//   * rows of the sparse matrix, in chunks of about equal nonzero count;
//   * points of the walk in Morton order, in blocks of `grain` points;
//   * blocks of the generic algorithms (tree build, sums).
// Each piece writes only its own outputs, so the only synchronization is the
// counter and the barrier at the end of each loop.
#pragma once

#include <cstdint>
#include <span>

#include "backends/thread_pool.hpp"
#include "core/driver.hpp"  // the backend interface and its types

namespace tsne {
    struct Pthreads {
        static constexpr const char *name = "pthreads";

        explicit Pthreads(int threads) : pool(threads) {
        }

        [[nodiscard]] int workers() const { return pool.size(); }

        template<class F>
        void for_blocks(std::int64_t nb, F &&f) {
            pool.for_blocks(nb, f);
        }

        void perplexity(const Csr &W, const kernels::PerplexityParams &p, std::span<double> pcond,
                        std::span<double> beta, std::span<const index_t> chunks) {
            pool.for_blocks(static_cast<std::int64_t>(chunks.size()) - 1, [&](std::int64_t c) {
                kernels::perplexity_rows(W, p, pcond, beta, chunks[c], chunks[c + 1]);
            });
        }

        void symmetrize(const Csr &W, std::span<const double> pcond,
                        std::span<const double> beta, std::span<double> P,
                        std::span<const index_t> chunks) {
            pool.for_blocks(static_cast<std::int64_t>(chunks.size()) - 1, [&](std::int64_t c) {
                kernels::symmetrize_rows(W, pcond, beta, P, chunks[c], chunks[c + 1]);
            });
        }

        void attraction(const Csr &W, std::span<const double> P, std::span<const double> Y,
                        std::span<double> F, std::span<const index_t> chunks) {
            pool.for_blocks(static_cast<std::int64_t>(chunks.size()) - 1, [&](std::int64_t c) {
                kernels::attraction_rows(W, P, Y, F, chunks[c], chunks[c + 1]);
            });
        }

        void repulsion_bh(const QuadTree &T, double theta, std::span<double> F, std::span<double> z,
                          std::span<std::int32_t> visits, std::int64_t grain) {
            const std::int64_t n = T.npoints();
            pool.for_blocks(par::num_blocks(n, grain), [&](std::int64_t b) {
                bh_walk_points(T, theta, F, z, visits, static_cast<index_t>(b * grain),
                               static_cast<index_t>(std::min(n, (b + 1) * grain)));
            });
        }

        void repulsion_direct(std::span<const double> x, std::span<const double> y,
                              std::span<double> F, std::span<double> z, std::int64_t grain) {
            const auto n = static_cast<std::int64_t>(x.size());
            pool.for_blocks(par::num_blocks(n, grain), [&](std::int64_t b) {
                kernels::direct_rows(x, y, F, z, static_cast<index_t>(b * grain),
                                     static_cast<index_t>(std::min(n, (b + 1) * grain)));
            });
        }

        ThreadPool pool;
    };
} // namespace tsne
