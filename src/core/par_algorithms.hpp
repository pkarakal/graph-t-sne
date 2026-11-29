// par_algorithms.hpp -- parallel building blocks written once, run on any
// backend.
//
// An executor `Exec` must provide
//     int  workers() const;
//     template <class F> void for_blocks(std::int64_t nblocks, F&& f);
// where for_blocks calls f(b) once for every b in [0, nblocks), in parallel,
// in any order, and returns when all calls are done. The backends implement
// it with a Pthreads pool, `#pragma omp for schedule(dynamic)`, or cilk_for.
//
// Every algorithm here gives the same result for any executor, any number of
// workers, and any order of the blocks: block boundaries never depend on the
// number of workers where the result could depend on them.
#pragma once

#include <algorithm>
#include <concepts>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

#include "core/types.hpp"

namespace tsne::par {
    template<class E>
    concept Executor = requires(E &e)
    {
        { e.workers() } -> std::convertible_to<int>;
        e.for_blocks(std::int64_t{1}, [](std::int64_t) {
        });
    };

    // Block b of nb equal blocks of [0, n).
    inline std::pair<std::int64_t, std::int64_t> block_range(std::int64_t n, std::int64_t nb,
                                                             std::int64_t b) {
        return {n * b / nb, n * (b + 1) / nb};
    }

    inline std::int64_t num_blocks(std::int64_t n, std::int64_t grain) {
        return n <= 0 ? 0 : (n + grain - 1) / grain;
    }

    // for i in [0, n) in blocks of `grain` indices: f(lo, hi).
    template<Executor E, class F>
    void for_range(E &ex, std::int64_t n, std::int64_t grain, F &&f) {
        const std::int64_t nb = num_blocks(n, grain);
        ex.for_blocks(nb, [&](std::int64_t b) { f(b * grain, std::min(n, (b + 1) * grain)); });
    }

    // Sum of x in a fixed order: blocks of a fixed size (independent of the
    // number of workers) summed in parallel, then the block sums in order. The
    // result is bit-identical on every backend and thread count, which a
    // reduction clause or a reducer would not guarantee.
    template<Executor E>
    double deterministic_sum(E &ex, std::span<const double> x) {
        constexpr std::int64_t kBlock = 8192;
        const auto n = static_cast<std::int64_t>(x.size());
        const std::int64_t nb = num_blocks(n, kBlock);
        std::vector<double> part(static_cast<std::size_t>(nb), 0.0);
        ex.for_blocks(nb, [&](std::int64_t b) {
            double s = 0.0;
            for (std::int64_t i = b * kBlock, e = std::min(n, (b + 1) * kBlock); i < e; ++i) s += x[i];
            part[b] = s;
        });
        double s = 0.0;
        for (double p: part) s += p;
        return s;
    }

    // In-place exclusive prefix sum; returns the total. Three passes (block
    // sums, scan of the block sums, apply) when large; sequential when small,
    // where a parallel pass would cost more than it saves.
    template<Executor E, class T>
    T exclusive_scan_inplace(E &ex, std::span<T> a) {
        const auto n = static_cast<std::int64_t>(a.size());
        constexpr std::int64_t kSeq = 1 << 15, kBlock = 1 << 14;
        auto seq_scan = [](T *p, std::int64_t m, T start) {
            T run = start;
            for (std::int64_t i = 0; i < m; ++i) {
                T t = p[i];
                p[i] = run;
                run += t;
            }
            return run;
        };
        if (n < kSeq || ex.workers() == 1) return seq_scan(a.data(), n, T{0});
        const std::int64_t nb = num_blocks(n, kBlock);
        std::vector<T> part(static_cast<std::size_t>(nb));
        ex.for_blocks(nb, [&](std::int64_t b) {
            T s{0};
            for (std::int64_t i = b * kBlock, e = std::min(n, (b + 1) * kBlock); i < e; ++i) s += a[i];
            part[b] = s;
        });
        const T total = seq_scan(part.data(), nb, T{0});
        ex.for_blocks(nb, [&](std::int64_t b) {
            const std::int64_t lo = b * kBlock, hi = std::min(n, (b + 1) * kBlock);
            seq_scan(a.data() + lo, hi - lo, part[b]);
        });
        return total;
    }

    // Stable LSD radix sort of (key, value) pairs on the low `key_bits` bits of
    // the key, 11 bits per pass. Each pass: per-block digit histograms in
    // parallel, a digit-major scan of the histograms, and a stable parallel
    // scatter (each block writes its own disjoint slots). Stability makes the
    // result unique, so it does not depend on the number of blocks.
    template<Executor E>
    void radix_sort_pairs(E &ex, std::vector<std::uint64_t> &key, std::vector<index_t> &val,
                          int key_bits) {
        constexpr int kRadix = 11;
        constexpr std::int64_t kBuckets = std::int64_t{1} << kRadix;
        const auto n = static_cast<std::int64_t>(key.size());
        if (n <= 1) return;
        // Enough blocks to balance, few enough that the histograms stay small.
        const std::int64_t nb =
                std::clamp<std::int64_t>(n / 32768, 1, std::max(1, ex.workers()) * 4);
        std::vector<std::uint64_t> key2(key.size());
        std::vector<index_t> val2(val.size());
        std::vector<std::int64_t> hist(static_cast<std::size_t>(nb * kBuckets));

        for (int shift = 0; shift < key_bits; shift += kRadix) {
            ex.for_blocks(nb, [&](std::int64_t b) {
                std::int64_t *h = hist.data() + b * kBuckets;
                std::fill(h, h + kBuckets, 0);
                auto [lo, hi] = block_range(n, nb, b);
                for (std::int64_t i = lo; i < hi; ++i) ++h[(key[i] >> shift) & (kBuckets - 1)];
            });
            // Skip a pass in which every key has the same digit (common in the top
            // bits when the points do not fill the bounding square).
            bool trivial = false;
            for (std::int64_t d = 0; d < kBuckets && !trivial; ++d) {
                std::int64_t c = 0;
                for (std::int64_t b = 0; b < nb; ++b) c += hist[b * kBuckets + d];
                if (c == n) trivial = true;
                if (c != 0) break;
            }
            if (trivial) continue;
            std::int64_t run = 0;
            for (std::int64_t d = 0; d < kBuckets; ++d)
                for (std::int64_t b = 0; b < nb; ++b) {
                    std::int64_t &h = hist[b * kBuckets + d];
                    const std::int64_t t = h;
                    h = run;
                    run += t;
                }
            ex.for_blocks(nb, [&](std::int64_t b) {
                std::int64_t *h = hist.data() + b * kBuckets;
                auto [lo, hi] = block_range(n, nb, b);
                for (std::int64_t i = lo; i < hi; ++i) {
                    const std::int64_t dst = h[(key[i] >> shift) & (kBuckets - 1)]++;
                    key2[dst] = key[i];
                    val2[dst] = val[i];
                }
            });
            key.swap(key2);
            val.swap(val2);
        }
    }
} // namespace tsne::par
