// unit_tests.cpp -- Boost.Test unit tests on synthetic data (no data files).
//
// Every test that involves parallel code runs on each backend compiled into
// this binary: seq, pthreads and openmp in tsne_unit; cilk in tsne_unit_cilk
// (built by OpenCilk's clang, with TSNE_TEST_CILK defined).
#define BOOST_TEST_MODULE tsne
#include <boost/mpl/list.hpp>
#include <boost/test/unit_test.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numeric>
#include <random>
#include <set>
#include <vector>

#include "backends/seq.hpp"
#ifdef TSNE_TEST_CILK
#include "backends/cilk.hpp"
#else
#include "backends/openmp.hpp"
#include "backends/pthreads.hpp"
#endif

using namespace tsne;

namespace {
    // A backend with a fixed number of workers, default-constructible for the
    // template test cases.
    template<class B, int P>
    struct With : B {
        With() : B(P) {
        }
    };

#ifdef TSNE_TEST_CILK
    using Backends = boost::mpl::list<With<Sequential, 1>, With<OpenCilk, 0> >;
#elif defined(TSNE_TEST_NO_OPENMP)
    // ThreadSanitizer builds: libomp is not instrumented, and TSan reports its
    // internal synchronization as races. Test our own (Pthreads) code only.
    using Backends = boost::mpl::list<With<Sequential, 1>, With<Pthreads, 1>, With<Pthreads, 4> >;
#else
    using Backends =
    boost::mpl::list<With<Sequential, 1>, With<Pthreads, 1>, With<Pthreads, 4>, With<OpenMP, 4> >;
#endif

    // Random symmetric graph with sorted rows, no self loops, weights in (0, 1];
    // a few hubs make the degrees uneven, as in the real graphs.
    Csr random_graph(index_t n, int avg_deg, bool weighted, unsigned seed) {
        std::mt19937 rng(seed);
        std::uniform_int_distribution<index_t> node(0, n - 1);
        std::uniform_real_distribution<double> w(0.01, 1.0);
        std::vector<std::set<index_t> > adj(static_cast<std::size_t>(n));
        std::vector<std::vector<double> > wt;
        const std::int64_t edges = static_cast<std::int64_t>(n) * avg_deg / 2;
        for (std::int64_t e = 0; e < edges; ++e) {
            index_t a = node(rng), b = (e % 7 == 0) ? node(rng) % 5 : node(rng); // hubs 0..4
            if (a != b) {
                adj[a].insert(b);
                adj[b].insert(a);
            }
        }
        Csr W;
        W.n = n;
        W.rowptr.assign(static_cast<std::size_t>(n) + 1, 0);
        for (index_t i = 0; i < n; ++i) W.rowptr[i + 1] = W.rowptr[i] + adj[i].size();
        W.col.resize(static_cast<std::size_t>(W.nnz()));
        W.val.resize(static_cast<std::size_t>(W.nnz()));
        // symmetric weights: w(a,b) from a hash of the unordered pair
        auto pair_w = [&](index_t a, index_t b) {
            if (!weighted) return 1.0;
            std::mt19937 r(seed * 7919u + static_cast<unsigned>(std::min(a, b)) * 104729u +
                           static_cast<unsigned>(std::max(a, b)));
            return w(r);
        };
        for (index_t i = 0; i < n; ++i) {
            offset_t k = W.rowptr[i];
            for (index_t j: adj[i]) {
                W.col[k] = j;
                W.val[k] = pair_w(i, j);
                ++k;
            }
        }
        return W;
    }

    // Points in a few Gaussian clusters, with some exact duplicates.
    std::vector<double> random_points(index_t n, unsigned seed) {
        std::mt19937 rng(seed);
        std::normal_distribution<double> g(0.0, 1.0);
        std::uniform_int_distribution<int> cl(0, 4);
        std::vector<double> Y(xy(n));
        for (index_t i = 0; i < n; ++i) {
            if (i > 10 && i % 50 == 0) {
                // duplicate an earlier point
                Y[xy(i)] = Y[xy((i - 7))];
                Y[xy(i) + 1] = Y[xy((i - 7)) + 1];
                continue;
            }
            const int c = cl(rng);
            Y[xy(i)] = 10.0 * c + g(rng) * (0.2 + c);
            Y[xy(i) + 1] = -5.0 * c + g(rng) * (0.2 + c);
        }
        return Y;
    }

    double row_entropy(std::span<const double> p) {
        double h = 0;
        for (double x: p)
            if (x > 0) h -= x * std::log(x);
        return h;
    }

    // Direct repulsion as reference, normalized.
    void direct_reference(const std::vector<double> &Y, std::vector<double> &F, double &Z) {
        const auto n = static_cast<index_t>(Y.size() / 2);
        std::vector<double> x(n), y(n), z(n);
        for (index_t i = 0; i < n; ++i) {
            x[i] = Y[xy(i)];
            y[i] = Y[xy(i) + 1];
        }
        F.assign(Y.size(), 0.0);
        kernels::direct_rows(x, y, F, z, 0, n);
        Z = std::accumulate(z.begin(), z.end(), 0.0);
        for (double &f: F) f /= Z;
    }

    template<class B>
    void bh_repulsion(B &be, const std::vector<double> &Y, int leaf, double theta,
                      std::vector<double> &F, double &Z, QuadTree *out = nullptr) {
        QuadTree T;
        build_tree(be, Y, leaf, T);
        centers_of_mass(be, T);
        const auto n = static_cast<std::int64_t>(Y.size() / 2);
        F.assign(Y.size(), 0.0);
        std::vector<double> z(static_cast<std::size_t>(n));
        be.repulsion_bh(T, theta, F, z, {}, 64);
        Z = par::deterministic_sum(be, z);
        for (double &f: F) f /= Z;
        if (out) *out = std::move(T);
    }

    double rel_err(const std::vector<double> &a, const std::vector<double> &ref) {
        return max_rel_error(a, ref);
    }
} // namespace

// ---------------------------------------------------------------------------
BOOST_AUTO_TEST_SUITE(work_split)

    BOOST_AUTO_TEST_CASE(row_chunks_cover_rows_and_balance) {
        const Csr W = random_graph(5000, 12, false, 1);
        for (offset_t target: {1, 64, 1000, 1 << 20}) {
            const auto b = kernels::balanced_row_chunks(W, target);
            BOOST_TEST(b.front() == 0);
            BOOST_TEST(b.back() == W.n);
            offset_t maxdeg = 0;
            for (index_t i = 0; i < W.n; ++i) maxdeg = std::max(maxdeg, W.degree(i));
            for (std::size_t c = 0; c + 1 < b.size(); ++c) {
                BOOST_TEST(b[c] < b[c + 1]);
                const offset_t work = (W.rowptr[b[c + 1]] + b[c + 1]) - (W.rowptr[b[c]] + b[c]);
                BOOST_TEST(work <= target + maxdeg + 1); // a chunk overshoots by < one row
            }
        }
    }

BOOST_AUTO_TEST_SUITE_END()

// ---------------------------------------------------------------------------
BOOST_AUTO_TEST_SUITE(probabilities)

    BOOST_AUTO_TEST_CASE(perplexity_rows_hit_target_entropy) {
        const Csr W = random_graph(3000, 30, true, 2);
        std::vector<double> pc(W.nnz()), beta(W.n);
        const kernels::PerplexityParams prm{.u = 10.0};
        kernels::perplexity_rows(W, prm, pc, beta, 0, W.n);
        for (index_t i = 0; i < W.n; ++i) {
            std::span<const double> row(pc.data() + W.rowptr[i], W.degree(i));
            if (row.empty()) continue;
            BOOST_TEST(std::accumulate(row.begin(), row.end(), 0.0) == 1.0,
                       boost::test_tools::tolerance(1e-12));
            const double d = static_cast<double>(row.size());
            if (d <= prm.u) {
                BOOST_TEST(beta[i] == 0.0);
                for (double p: row)
                    BOOST_TEST(p == 1.0 / d);
            } else {
                BOOST_TEST(beta[i] > 0.0);
                BOOST_TEST(std::abs(row_entropy(row) - std::log(prm.u)) < 1e-4);
            }
        }
    }

    BOOST_AUTO_TEST_CASE(equal_weights_are_uniform) {
        const Csr W = random_graph(500, 40, false, 3); // unweighted: all w = 1
        std::vector<double> pc(W.nnz()), beta(W.n);
        kernels::perplexity_rows(W, {.u = 10.0}, pc, beta, 0, W.n);
        for (index_t i = 0; i < W.n; ++i) {
            BOOST_TEST(beta[i] == 0.0);
            for (offset_t k = W.rowptr[i]; k < W.rowptr[i + 1]; ++k)
                BOOST_TEST(pc[k] == 1.0 / static_cast<double>(W.degree(i)));
        }
    }

    BOOST_AUTO_TEST_CASE(unreachable_target_stays_finite) {
        // 12 neighbors at the max weight, u = 10: H >= log 12 > log 10 for every beta.
        Csr W;
        W.n = 31;
        W.rowptr = {0, 30};
        for (index_t j = 1; j <= 30; ++j) {
            W.col.push_back(j);
            W.val.push_back(j <= 12 ? 1.0 : 0.5);
        }
        for (index_t j = 1; j <= 30; ++j) W.rowptr.push_back(30);
        std::vector<double> pc(30), beta(31);
        kernels::perplexity_rows(W, {.u = 10.0}, pc, beta, 0, 1);
        BOOST_TEST(std::isfinite(beta[0]));
        BOOST_TEST(std::accumulate(pc.begin(), pc.end(), 0.0) == 1.0,
                   boost::test_tools::tolerance(1e-12));
        BOOST_TEST(pc[0] == 1.0 / 12.0, boost::test_tools::tolerance(1e-9));
    }

    BOOST_AUTO_TEST_CASE_TEMPLATE(symmetric_P_sums_to_one, B, Backends) {
        B be;
        for (bool weighted: {true, false}) {
            const Csr W = random_graph(4000, 16, weighted, 4);
            std::vector<double> pc(W.nnz()), beta(W.n), P(W.nnz());
            const auto chunks = kernels::balanced_row_chunks(W, 256);
            be.perplexity(W, {.u = 10.0}, pc, beta, chunks);
            be.symmetrize(W, pc, beta, P, chunks);
            BOOST_TEST(std::accumulate(P.begin(), P.end(), 0.0) == 1.0,
                       boost::test_tools::tolerance(1e-10));
            for (index_t i = 0; i < W.n; ++i)
                for (offset_t k = W.rowptr[i]; k < W.rowptr[i + 1]; ++k) {
                    const index_t j = W.col[k];
                    const auto *m = std::lower_bound(W.col.data() + W.rowptr[j],
                                                     W.col.data() + W.rowptr[j + 1], i);
                    BOOST_TEST(P[k] == P[m - W.col.data()]); // bitwise symmetric
                }
        }
    }

BOOST_AUTO_TEST_SUITE_END()

// ---------------------------------------------------------------------------
BOOST_AUTO_TEST_SUITE(attraction)

    BOOST_AUTO_TEST_CASE_TEMPLATE(matches_naive_sum, B, Backends) {
        B be;
        const Csr W = random_graph(3000, 20, true, 5);
        const auto Y = random_points(W.n, 6);
        std::vector<double> P(W.val), F(xy(W.n)), Fref(xy(W.n), 0.0);
        be.attraction(W, P, Y, F, kernels::balanced_row_chunks(W, 100));
        for (index_t i = 0; i < W.n; ++i)
            for (offset_t k = W.rowptr[i]; k < W.rowptr[i + 1]; ++k) {
                const index_t j = W.col[k];
                const double dx = Y[xy(i)] - Y[xy(j)], dy = Y[xy(i) + 1] - Y[xy(j) + 1];
                const double q = 1.0 / (1.0 + dx * dx + dy * dy);
                Fref[xy(i)] += P[k] * q * dx;
                Fref[xy(i) + 1] += P[k] * q * dy;
            }
        BOOST_TEST(rel_err(F, Fref) < 1e-13);
    }

BOOST_AUTO_TEST_SUITE_END()

// ---------------------------------------------------------------------------
BOOST_AUTO_TEST_SUITE(parallel_algorithms)

    BOOST_AUTO_TEST_CASE_TEMPLATE(radix_sort_is_a_stable_sort, B, Backends) {
        B be;
        std::mt19937_64 rng(7);  // NOLINT(bugprone-random-generator-seed): reproducible test
        for (std::size_t n: {0u, 1u, 1000u, 300000u}) {
            std::vector<std::uint64_t> key(n);
            for (auto &k: key) k = rng() & ((1ull << 42) - 1) & ~0xFFull; // ties likely
            std::vector<index_t> val(n);
            std::iota(val.begin(), val.end(), 0);
            std::vector<std::pair<std::uint64_t, index_t> > ref(n);
            for (std::size_t i = 0; i < n; ++i) ref[i] = {key[i], val[i]};
            std::stable_sort(ref.begin(), ref.end(),
                             [](const auto &a, const auto &b) { return a.first < b.first; });
            par::radix_sort_pairs(be, key, val, 42);
            bool same = true;
            for (std::size_t i = 0; i < n; ++i) same &= key[i] == ref[i].first && val[i] == ref[i].second;
            BOOST_TEST(same);
        }
    }

    BOOST_AUTO_TEST_CASE_TEMPLATE(exclusive_scan_matches_std, B, Backends) {
        B be;
        for (std::size_t n: {0u, 5u, 40000u, 1000000u}) {
            std::vector<index_t> a(n);
            for (std::size_t i = 0; i < n; ++i) a[i] = static_cast<index_t>(i % 5);
            std::vector<index_t> ref(n);
            std::exclusive_scan(a.begin(), a.end(), ref.begin(), 0);
            const index_t total = par::exclusive_scan_inplace(be, std::span<index_t>(a));
            BOOST_TEST(a == ref, boost::test_tools::per_element());
            BOOST_TEST(total == (n ? ref.back() + static_cast<index_t>((n - 1) % 5) : 0));
        }
    }

    BOOST_AUTO_TEST_CASE_TEMPLATE(deterministic_sum_is_bit_identical, B, Backends) {
        B be;
        Sequential seq(1);
        std::mt19937 rng(8);  // NOLINT(bugprone-random-generator-seed): reproducible test
        std::uniform_real_distribution<double> u(-1, 1);
        std::vector<double> x(1000003);
        for (auto &v: x) v = u(rng) * std::exp(10 * u(rng));
        const double a = par::deterministic_sum(be, x), b = par::deterministic_sum(seq, x);
        // Bitwise on purpose: the claim under test is "same bits".
        BOOST_TEST(std::memcmp(&a, &b, sizeof a) == 0); // NOLINT(bugprone-suspicious-memory-comparison)
    }

BOOST_AUTO_TEST_SUITE_END()

// ---------------------------------------------------------------------------
BOOST_AUTO_TEST_SUITE(quadtree)

    BOOST_AUTO_TEST_CASE_TEMPLATE(structure_invariants, B, Backends) {
        B be;
        const index_t n = 50000;
        const auto Y = random_points(n, 9);
        for (int leaf: {1, 8, 64}) {
            QuadTree T;
            build_tree(be, Y, leaf, T);
            centers_of_mass(be, T);
            BOOST_TEST(std::is_sorted(T.code.begin(), T.code.end()));
            std::vector<index_t> p = T.perm;
            std::sort(p.begin(), p.end());
            bool is_perm = true;
            for (index_t i = 0; i < n; ++i) is_perm &= p[i] == i;
            BOOST_TEST(is_perm);
            BOOST_TEST(T.nodes[0].begin == 0);
            BOOST_TEST(T.nodes[0].end == n);
            std::int64_t leaf_points = 0;
            bool ok = true;
            for (int l = 0; l < T.depth(); ++l)
                for (index_t c = T.level_begin[l]; c < T.level_begin[l + 1]; ++c) {
                    const Node &nd = T.nodes[c];
                    ok &= nd.level == l && nd.count() > 0;
                    if (nd.nchild == 0) {
                        leaf_points += nd.count();
                        ok &= nd.count() <= leaf || nd.level == QuadTree::kMaxDepth;
                        continue;
                    }
                    // children partition the parent, in order, one level down
                    index_t at = nd.begin;
                    for (index_t k = nd.child; k < nd.child + nd.nchild; ++k) {
                        ok &= T.nodes[k].begin == at && T.nodes[k].level == l + 1;
                        at = T.nodes[k].end;
                    }
                    ok &= at == nd.end && nd.count() > leaf;
                    // center of mass = mean of the points
                    double sx = 0, sy = 0;
                    for (index_t s = nd.begin; s < nd.end; ++s) {
                        sx += T.xs[s];
                        sy += T.ys[s];
                    }
                    ok &= std::abs(sx / nd.count() - nd.cx) <= 1e-9 * (1 + std::abs(nd.cx));
                    ok &= std::abs(sy / nd.count() - nd.cy) <= 1e-9 * (1 + std::abs(nd.cy));
                }
            BOOST_TEST(ok);
            BOOST_TEST(leaf_points == n);
        }
    }

    BOOST_AUTO_TEST_CASE_TEMPLATE(theta_zero_is_the_direct_sum, B, Backends) {
        B be;
        const auto Y = random_points(4000, 10);
        std::vector<double> Fd, Fb;
        double Zd, Zb;
        direct_reference(Y, Fd, Zd);
        bh_repulsion(be, Y, 4, 0.0, Fb, Zb);
        BOOST_TEST(std::abs(Zb - Zd) / Zd < 1e-12);
        BOOST_TEST(rel_err(Fb, Fd) < 1e-12);
    }

    BOOST_AUTO_TEST_CASE_TEMPLATE(theta_half_is_accurate, B, Backends) {
        B be;
        const auto Y = random_points(20000, 11);
        std::vector<double> Fd, Fb;
        double Zd, Zb;
        direct_reference(Y, Fd, Zd);
        for (int leaf: {1, 8, 32}) {
            bh_repulsion(be, Y, leaf, 0.5, Fb, Zb);
            BOOST_TEST(std::abs(Zb - Zd) / Zd < 1e-2);
            BOOST_TEST(rel_err(Fb, Fd) < 2e-2);
        }
    }

    BOOST_AUTO_TEST_CASE_TEMPLATE(coincident_points, B, Backends) {
        // All points at one place: the tree cannot split them (one leaf at the
        // maximum depth), every pair adds exactly 1 to Z, and there is no force.
        B be;
        const index_t n = 300;
        std::vector<double> Y(xy(n), 3.25);
        std::vector<double> F;
        double Z;
        QuadTree T;
        bh_repulsion(be, Y, 8, 0.5, F, Z, &T);
        BOOST_TEST(Z == static_cast<double>(n) * (n - 1));
        BOOST_TEST(*std::max_element(F.begin(), F.end()) == 0.0);
        BOOST_TEST(*std::min_element(F.begin(), F.end()) == 0.0);
    }

    BOOST_AUTO_TEST_CASE_TEMPLATE(backends_agree_bit_for_bit, B, Backends) {
        B be;
        Sequential seq(1);
        const auto Y = random_points(30000, 12);
        std::vector<double> Fa, Fb;
        double Za, Zb;
        bh_repulsion(be, Y, 8, 0.5, Fa, Za);
        bh_repulsion(seq, Y, 8, 0.5, Fb, Zb);
        // Bitwise on purpose: the claim under test is "same bits".
        BOOST_TEST(std::memcmp(&Za, &Zb, sizeof Za) == 0); // NOLINT(bugprone-suspicious-memory-comparison)
        BOOST_TEST(std::memcmp(Fa.data(), Fb.data(), Fa.size() * sizeof(double)) == 0);
    }

BOOST_AUTO_TEST_SUITE_END()
