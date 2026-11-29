// kernels.hpp -- the sequential work on one range of rows or points.
//
// Every backend splits the work into independent ranges and calls these on
// each range; they never write outside their range, so no synchronization
// is needed inside. Each output element is computed by exactly one call, in
// a fixed order, so all backends produce bit-identical results for any
// number of threads and any schedule.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <span>
#include <vector>

#include "core/types.hpp"

namespace tsne::kernels {
    // ---------------------------------------------------------------------------
    // Work splitting for rows of a sparse matrix
    // ---------------------------------------------------------------------------

    // Boundaries of row chunks holding about `target` nonzeros each (plus one row
    // each, so that rows with no neighbors still count as work). A chunk never
    // splits a row, so a row of degree 3,299 is one indivisible piece. The
    // row pointer is already the prefix sum of the work, so each boundary is a
    // binary search. Returns b with chunk c = rows [b[c], b[c+1]).
    inline std::vector<index_t> balanced_row_chunks(const Csr &A, offset_t target) {
        const index_t n = A.n;
        const offset_t total = A.nnz() + n;
        target = std::max<offset_t>(target, 1);
        std::vector<index_t> b{0};
        index_t r = 0;
        while (r < n) {
            // smallest row end e > r with (rowptr[e] + e) - (rowptr[r] + r) >= target
            const offset_t want = std::min(A.rowptr[r] + r + target, total);
            index_t lo = r + 1, hi = n;
            while (lo < hi) {
                index_t mid = lo + (hi - lo) / 2;
                if (A.rowptr[mid] + mid >= want) hi = mid;
                else lo = mid + 1;
            }
            r = lo;
            b.push_back(r);
        }
        return b;
    }

    // ---------------------------------------------------------------------------
    // Step 1a: conditional probabilities p_{j|i} with a local beta_i per row
    // ---------------------------------------------------------------------------

    struct PerplexityParams {
        double u = 10.0; // perplexity
        double tol = 1e-5; // |H_i - log min(u, d_i)|
        int max_iter = 200; // doubling + bisection steps
    };

    // Rows [r0, r1). Writes pcond[k] = p_{j|i} for the entries k of row i, and
    // beta[i] (0 for uniform rows). pcond is used as scratch for log(w/wmax).
    inline void perplexity_rows(const Csr &W, const PerplexityParams &prm,
                                std::span<double> pcond, std::span<double> beta,
                                index_t r0, index_t r1) {
        for (index_t i = r0; i < r1; ++i) {
            const offset_t a = W.rowptr[i], e = W.rowptr[i + 1];
            const offset_t d = e - a;
            beta[i] = 0.0;
            if (d == 0) continue;
            double wmax = W.val[a], wmin = W.val[a];
            for (offset_t k = a + 1; k < e; ++k) {
                wmax = std::max(wmax, W.val[k]);
                wmin = std::min(wmin, W.val[k]);
            }
            // u >= d_i: target entropy log d_i is reached at beta = 0.
            // All weights equal: every beta gives the uniform row.
            if (prm.u >= static_cast<double>(d) || wmax == wmin) {
                const double p = 1.0 / static_cast<double>(d);
                for (offset_t k = a; k < e; ++k) pcond[k] = p;
                continue;
            }
            // l_k = log(w_k / wmax) <= 0; p_k ~ exp(beta l_k) never overflows.
            for (offset_t k = a; k < e; ++k) pcond[k] = std::log(W.val[k] / wmax);
            const double target = std::log(prm.u); // min(u, d) = u here

            // H(beta) = log S - beta T / S, S = sum exp(beta l), T = sum exp(beta l) l.
            // H decreases with beta: double beta until H < target, then bisect.
            auto entropy = [&](double b, double &S) {
                double s = 0.0, t = 0.0;
                for (offset_t k = a; k < e; ++k) {
                    const double x = std::exp(b * pcond[k]);
                    s += x;
                    t += x * pcond[k];
                }
                S = s;
                return std::log(s) - b * t / s;
            };
            double b = 1.0, lo = 0.0, hi = std::numeric_limits<double>::infinity();
            double S = 0.0;
            for (int it = 0; it < prm.max_iter; ++it) {
                const double H = entropy(b, S);
                if (std::abs(H - target) < prm.tol) break;
                if (H > target) {
                    // too flat: sharpen
                    lo = b;
                    b = std::isinf(hi) ? 2.0 * b : 0.5 * (lo + hi);
                } else {
                    hi = b;
                    b = 0.5 * (lo + hi);
                }
            }
            entropy(b, S);
            const double inv = 1.0 / S;
            for (offset_t k = a; k < e; ++k) pcond[k] = std::exp(b * pcond[k]) * inv;
            beta[i] = b;
        }
    }

    // ---------------------------------------------------------------------------
    // Step 1b: symmetrize, p_ij = (p_{j|i} + p_{i|j}) / 2n
    // ---------------------------------------------------------------------------

    // The pattern is symmetric and each row is sorted, so the mirror (j, i) of
    // entry (i, j) is found by binary search in row j: O(nnz log d), with no
    // transpose buffer and no atomics. If row j is uniform (beta_j = 0, always
    // so in unweighted graphs) the mirror value is 1/d_j and the search, a cache
    // miss into a random row, is skipped; 1.0/d_j is the very value stored there,
    // so the result is the same bit for bit. Rows [r0, r1).
    inline void symmetrize_rows(const Csr &W, std::span<const double> pcond,
                                std::span<const double> beta, std::span<double> P,
                                index_t r0, index_t r1) {
        const double scale = 0.5 / static_cast<double>(W.n);
        for (index_t i = r0; i < r1; ++i) {
            for (offset_t k = W.rowptr[i]; k < W.rowptr[i + 1]; ++k) {
                const index_t j = W.col[k];
                if (beta[j] == 0.0) {
                    P[k] = (pcond[k] + 1.0 / static_cast<double>(W.degree(j))) * scale;
                    continue;
                }
                const index_t *first = W.col.data() + W.rowptr[j];
                const index_t *last = W.col.data() + W.rowptr[j + 1];
                const index_t *m = std::lower_bound(first, last, i);
                // (m == last || *m != i) cannot happen for a symmetric pattern; the
                // reader checks the pattern, so this is just a guard.
                const double back = (m != last && *m == i) ? pcond[m - W.col.data()] : 0.0;
                P[k] = (pcond[k] + back) * scale;
            }
        }
    }

    // ---------------------------------------------------------------------------
    // Step 2: attraction, F_i = sum_j p_ij (1 + |y_i - y_j|^2)^{-1} (y_i - y_j)
    // ---------------------------------------------------------------------------

    // The sparse x dense product (D - A) Y^T, with A computed on the fly. Per
    // nonzero: one column index (4 B) and one value (8 B) streamed, and one
    // random 16 B gather of y_j. Rows [r0, r1).
    // P has the pattern of W, so the product takes W's pattern and P's values.
    inline void attraction_rows(const Csr &W, std::span<const double> P, std::span<const double> Y,
                                std::span<double> F, index_t r0, index_t r1) {
        const index_t *__restrict col = W.col.data();
        const double *__restrict val = P.data();
        const double *__restrict y = Y.data();
        for (index_t i = r0; i < r1; ++i) {
            const double xi = y[xy(i)], yi = y[xy(i) + 1];
            double fx = 0.0, fy = 0.0;
            for (offset_t k = W.rowptr[i]; k < W.rowptr[i + 1]; ++k) {
                const index_t j = col[k];
                const double dx = xi - y[xy(j)], dy = yi - y[xy(j) + 1];
                const double a = val[k] / (1.0 + dx * dx + dy * dy);
                fx += a * dx;
                fy += a * dy;
            }
            F[xy(i)] = fx;
            F[xy(i) + 1] = fy;
        }
    }

    // ---------------------------------------------------------------------------
    // Direct O(n^2) repulsion (for checking Barnes-Hut, and for small n)
    // ---------------------------------------------------------------------------

    // Rows [r0, r1) of the all-pairs sum, on points in SoA form (x[], y[]) so
    // the inner loop vectorizes. The j = i term contributes exactly 1 to z and 0
    // to the force, so instead of a branch we subtract it at the end.
    // F gets the unnormalized repulsion, z[i] = sum_{j != i} (1 + d_ij^2)^{-1}.
    inline void direct_rows(std::span<const double> x, std::span<const double> y,
                            std::span<double> F, std::span<double> z,
                            index_t r0, index_t r1) {
        const auto n = static_cast<index_t>(x.size());
        const double *__restrict px = x.data();
        const double *__restrict py = y.data();
        for (index_t i = r0; i < r1; ++i) {
            const double xi = px[i], yi = py[i];
            double fx = 0.0, fy = 0.0, zi = 0.0;
#pragma omp simd reduction(+ : fx, fy, zi)
            for (index_t j = 0; j < n; ++j) {
                const double dx = xi - px[j], dy = yi - py[j];
                const double q = 1.0 / (1.0 + dx * dx + dy * dy);
                zi += q;
                const double q2 = q * q;
                fx += q2 * dx;
                fy += q2 * dy;
            }
            F[xy(i)] = fx;
            F[xy(i) + 1] = fy;
            z[i] = zi - 1.0;
        }
    }
} // namespace tsne::kernels
