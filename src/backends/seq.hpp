// seq.hpp -- the sequential baseline: the same kernels, one range each.
#pragma once

#include <cstdint>
#include <span>

#include "core/driver.hpp"  // the backend interface and its types

namespace tsne {
    struct Sequential {
        static constexpr const char *name = "seq";

        explicit Sequential(int /*threads*/) {
        }

        [[nodiscard]] int workers() const { return 1; }

        template<class F>
        void for_blocks(std::int64_t nb, F &&f) {
            for (std::int64_t b = 0; b < nb; ++b) f(b);
        }

        void perplexity(const Csr &W, const kernels::PerplexityParams &p, std::span<double> pcond,
                        std::span<double> beta, std::span<const index_t> /*chunks*/) {
            kernels::perplexity_rows(W, p, pcond, beta, 0, W.n);
        }

        void symmetrize(const Csr &W, std::span<const double> pcond,
                        std::span<const double> beta, std::span<double> P,
                        std::span<const index_t> /*chunks*/) {
            kernels::symmetrize_rows(W, pcond, beta, P, 0, W.n);
        }

        void attraction(const Csr &W, std::span<const double> P, std::span<const double> Y,
                        std::span<double> F, std::span<const index_t> /*chunks*/) {
            kernels::attraction_rows(W, P, Y, F, 0, W.n);
        }

        void repulsion_bh(const QuadTree &T, double theta, std::span<double> F, std::span<double> z,
                          std::span<std::int32_t> visits, std::int64_t /*grain*/) {
            bh_walk_points(T, theta, F, z, visits, 0, T.npoints());
        }

        void repulsion_direct(std::span<const double> x, std::span<const double> y,
                              std::span<double> F, std::span<double> z, std::int64_t /*grain*/) {
            kernels::direct_rows(x, y, F, z, 0, static_cast<index_t>(x.size()));
        }
    };
} // namespace tsne
