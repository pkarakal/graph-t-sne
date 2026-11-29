// openmp.hpp -- the OpenMP backend.
//
// Every phase is a worksharing loop over independent pieces:
//   * rows of the sparse matrix, in chunks of about equal nonzero count
//     (balanced_row_chunks), handed out with schedule(dynamic, 1): the cost of
//     a row is proportional to its degree, which ranges from 1 to 3,299;
//   * points of the walk in Morton order, in blocks of `grain` points,
//     schedule(dynamic): dense regions cost more cells per point;
//   * blocks of the generic algorithms (tree build, sums), schedule(dynamic).
// No reduction clauses: Z is summed by deterministic_sum so the result does
// not depend on the thread count.
#pragma once

#include <omp.h>

#include <cstdint>
#include <span>

#include "core/driver.hpp"  // the backend interface and its types

namespace tsne {
    struct OpenMP {
        static constexpr const char *name = "openmp";

        explicit OpenMP(int threads) {
            if (threads > 0) omp_set_num_threads(threads);
        }

        [[nodiscard]] int workers() const { return omp_get_max_threads(); }

        template<class F>
        void for_blocks(std::int64_t nb, F &&f) {
            if (nb == 1) {
                // skip the fork for tiny loops (top tree levels)
                f(0);
                return;
            }
#pragma omp parallel for schedule(dynamic, 1)
            for (std::int64_t b = 0; b < nb; ++b) f(b);
        }

        void perplexity(const Csr &W, const kernels::PerplexityParams &p, std::span<double> pcond,
                        std::span<double> beta, std::span<const index_t> chunks) {
            const auto nc = static_cast<std::int64_t>(chunks.size()) - 1;
#pragma omp parallel for schedule(dynamic, 1)
            for (std::int64_t c = 0; c < nc; ++c)
                kernels::perplexity_rows(W, p, pcond, beta, chunks[c], chunks[c + 1]);
        }

        void symmetrize(const Csr &W, std::span<const double> pcond,
                        std::span<const double> beta, std::span<double> P,
                        std::span<const index_t> chunks) {
            const auto nc = static_cast<std::int64_t>(chunks.size()) - 1;
#pragma omp parallel for schedule(dynamic, 1)
            for (std::int64_t c = 0; c < nc; ++c)
                kernels::symmetrize_rows(W, pcond, beta, P, chunks[c], chunks[c + 1]);
        }

        void attraction(const Csr &W, std::span<const double> P, std::span<const double> Y,
                        std::span<double> F, std::span<const index_t> chunks) {
            const auto nc = static_cast<std::int64_t>(chunks.size()) - 1;
#pragma omp parallel for schedule(dynamic, 1)
            for (std::int64_t c = 0; c < nc; ++c)
                kernels::attraction_rows(W, P, Y, F, chunks[c], chunks[c + 1]);
        }

        void repulsion_bh(const QuadTree &T, double theta, std::span<double> F, std::span<double> z,
                          std::span<std::int32_t> visits, std::int64_t grain) {
            const std::int64_t n = T.npoints();
#pragma omp parallel for schedule(dynamic, 1)
            for (std::int64_t s = 0; s < n; s += grain)
                bh_walk_points(T, theta, F, z, visits, static_cast<index_t>(s),
                               static_cast<index_t>(std::min(n, s + grain)));
        }

        void repulsion_direct(std::span<const double> x, std::span<const double> y,
                              std::span<double> F, std::span<double> z, std::int64_t grain) {
            const auto n = static_cast<std::int64_t>(x.size());
#pragma omp parallel for schedule(dynamic, 1)
            for (std::int64_t i = 0; i < n; i += grain)
                kernels::direct_rows(x, y, F, z, static_cast<index_t>(i),
                                     static_cast<index_t>(std::min(n, i + grain)));
        }
    };
} // namespace tsne
