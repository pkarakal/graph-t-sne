// quadtree.hpp -- an adaptive quadtree over Morton-sorted points, and the
// Barnes-Hut walk.
//
// Construction (all steps parallel, see build_tree):
//   1. bounding square of the points (block min/max);
//   2. a 42-bit Morton code per point: 21 bits per axis, interleaved, so
//      that the points of every quadtree cell are contiguous in code order;
//   3. a radix sort of the codes, carrying the point ids;
//   4. the topology, one level at a time (breadth first): every cell of the
//      level with more than m points finds its non-empty quadrants by three
//      binary searches in its code range; a prefix sum of the child counts
//      gives where the next level's cells go; then the children are written.
// Cells are stored level by level, and the children of a cell are
// contiguous. A cell is a range [begin, end) of the sorted points.
//
// Centers of mass (centers_of_mass): bottom-up, one level at a time; a leaf
// averages its points, an inner cell combines its (at most 4) children.
//
// Walk (bh_walk_points): for one point, a depth-first walk with an explicit
// stack. A cell is accepted as a whole if r_cell / |y_i - y_cell| < theta,
// with r_cell the diagonal of the cell's square, and never if it contains
// y_i itself; a leaf that is not accepted is summed point by point, skipping
// y_i by its index (so coincident points still count in Z).
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <span>
#include <vector>

#include "core/par_algorithms.hpp"
#include "core/timer.hpp"
#include "core/types.hpp"

namespace tsne {
    struct Node {
        // 32 bytes: two per cache line
        double cx = 0, cy = 0; // center of mass
        index_t begin = 0; // sorted points [begin, end)
        index_t end = 0;
        index_t child = -1; // first child; children are contiguous
        std::int16_t nchild = 0; // 0: leaf
        std::int16_t level = 0; // root: 0; side = root side / 2^level
        [[nodiscard]] index_t count() const { return end - begin; }
    };

    static_assert(sizeof(Node) == 32);

    struct QuadTree {
        static constexpr int kBits = 21; // per axis
        static constexpr int kMaxDepth = kBits; // a cell at kMaxDepth is a leaf
        int leaf_cap = 8; // m
        double x0 = 0, y0 = 0, side = 1; // the root square
        std::array<double, kMaxDepth + 1> diag2{}; // squared cell diagonal by level
        std::vector<std::uint64_t> code; // sorted Morton codes
        std::vector<index_t> perm; // sorted position -> point id
        std::vector<double> xs, ys; // sorted coordinates (SoA)
        std::vector<Node> nodes; // level by level
        std::vector<index_t> level_begin; // level l = nodes [level_begin[l], level_begin[l+1])

        [[nodiscard]] int depth() const { return static_cast<int>(level_begin.size()) - 1; }
        [[nodiscard]] index_t npoints() const { return static_cast<index_t>(perm.size()); }
    };

    struct TreeBuildTimes {
        double bbox_morton = 0, sort = 0, topology = 0;
    };

    namespace detail {
        // Spread the low 32 bits of x to the even bit positions.
        inline std::uint64_t spread_bits(std::uint64_t x) {
            x &= 0xFFFFFFFFull;
            x = (x | (x << 16)) & 0x0000FFFF0000FFFFull;
            x = (x | (x << 8)) & 0x00FF00FF00FF00FFull;
            x = (x | (x << 4)) & 0x0F0F0F0F0F0F0F0Full;
            x = (x | (x << 2)) & 0x3333333333333333ull;
            x = (x | (x << 1)) & 0x5555555555555555ull;
            return x;
        }

        // The quadrant boundaries of cell [b, e) at `level`: its points with digit
        // q are [s[q], s[q+1]). The digit is the pair of code bits for this level.
        inline void split4(const std::uint64_t *code, index_t b, index_t e, int level,
                           std::array<index_t, 5> &s) {
            const int shift = 2 * (QuadTree::kBits - 1 - level);
            s[0] = b;
            s[4] = e;
            for (std::uint64_t q = 1; q < 4; ++q) {
                const std::uint64_t *p = std::partition_point(
                    code + s[q - 1], code + e, [&](std::uint64_t c) { return ((c >> shift) & 3u) < q; });
                s[q] = static_cast<index_t>(p - code);
            }
        }

        inline bool splits(const Node &nd, int leaf_cap) {
            return nd.count() > leaf_cap && nd.level < QuadTree::kMaxDepth;
        }
    } // namespace detail

    template<par::Executor E>
    void build_tree(E &ex, std::span<const double> Y, int leaf_cap, QuadTree &T,
                    TreeBuildTimes *times = nullptr) {
        const auto n = static_cast<std::int64_t>(Y.size() / 2);
        T.leaf_cap = std::max(1, leaf_cap);
        Timer timer;

        // 1. Bounding square.
        constexpr std::int64_t kGrain = 1 << 14;
        const std::int64_t nb = std::max<std::int64_t>(1, par::num_blocks(n, kGrain));
        std::vector<std::array<double, 4> > box(static_cast<std::size_t>(nb));
        ex.for_blocks(nb, [&](std::int64_t b) {
            constexpr double inf = std::numeric_limits<double>::infinity();
            std::array<double, 4> m{inf, inf, -inf, -inf};
            for (std::int64_t i = b * kGrain, e = std::min(n, (b + 1) * kGrain); i < e; ++i) {
                m[0] = std::min(m[0], Y[xy(i)]);
                m[1] = std::min(m[1], Y[xy(i) + 1]);
                m[2] = std::max(m[2], Y[xy(i)]);
                m[3] = std::max(m[3], Y[xy(i) + 1]);
            }
            box[b] = m;
        });
        std::array<double, 4> bb = box[0];
        for (const auto &m: box) {
            bb[0] = std::min(bb[0], m[0]);
            bb[1] = std::min(bb[1], m[1]);
            bb[2] = std::max(bb[2], m[2]);
            bb[3] = std::max(bb[3], m[3]);
        }
        T.x0 = bb[0];
        T.y0 = bb[1];
        T.side = std::max(bb[2] - bb[0], bb[3] - bb[1]);
        if (!(T.side > 0)) T.side = 1.0; // n <= 1, or all points coincide
        for (int l = 0; l <= QuadTree::kMaxDepth; ++l) {
            const double s = std::ldexp(T.side, -l);
            T.diag2[l] = 2.0 * s * s;
        }

        // 2. Morton codes.
        T.code.resize(static_cast<std::size_t>(n));
        T.perm.resize(static_cast<std::size_t>(n));
        {
            constexpr auto kCells = static_cast<double>(1u << QuadTree::kBits);
            constexpr std::uint64_t kMaxQ = (1u << QuadTree::kBits) - 1;
            const double scale = kCells / T.side;
            par::for_range(ex, n, kGrain, [&](std::int64_t lo, std::int64_t hi) {
                for (std::int64_t i = lo; i < hi; ++i) {
                    const auto qx = std::min(static_cast<std::uint64_t>((Y[xy(i)] - T.x0) * scale), kMaxQ);
                    const auto qy = std::min(static_cast<std::uint64_t>((Y[xy(i) + 1] - T.y0) * scale), kMaxQ);
                    T.code[i] = detail::spread_bits(qx) | (detail::spread_bits(qy) << 1);
                    T.perm[i] = static_cast<index_t>(i);
                }
            });
        }
        if (times) times->bbox_morton = timer.lap();

        // 3. Sort the points by code, then gather their coordinates in that order.
        par::radix_sort_pairs(ex, T.code, T.perm, 2 * QuadTree::kBits);
        T.xs.resize(static_cast<std::size_t>(n));
        T.ys.resize(static_cast<std::size_t>(n));
        par::for_range(ex, n, kGrain, [&](std::int64_t lo, std::int64_t hi) {
            for (std::int64_t s = lo; s < hi; ++s) {
                T.xs[s] = Y[xy(T.perm[s])];
                T.ys[s] = Y[xy(T.perm[s]) + 1];
            }
        });
        if (times) times->sort = timer.lap();

        // 4. Topology, level by level.
        T.nodes.clear();
        T.nodes.reserve(static_cast<std::size_t>(2 * n / T.leaf_cap + 1024));
        Node root;
        root.begin = 0;
        root.end = static_cast<index_t>(n);
        T.nodes.push_back(root);
        T.level_begin.assign({0, 1});
        std::vector<index_t> off;
        constexpr std::int64_t kNodeGrain = 256;
        const std::uint64_t *code = T.code.data();
        for (int l = 0; l < QuadTree::kMaxDepth; ++l) {
            const index_t lb = T.level_begin[l], le = T.level_begin[l + 1];
            const std::int64_t m = le - lb;
            off.assign(static_cast<std::size_t>(m), 0);
            par::for_range(ex, m, kNodeGrain, [&](std::int64_t lo, std::int64_t hi) {
                std::array<index_t, 5> s{};
                for (std::int64_t i = lo; i < hi; ++i) {
                    const Node &nd = T.nodes[lb + i];
                    if (!detail::splits(nd, T.leaf_cap)) continue;
                    detail::split4(code, nd.begin, nd.end, l, s);
                    index_t c = 0;
                    for (int q = 0; q < 4; ++q) c += (s[q + 1] > s[q]);
                    off[i] = c;
                }
            });
            const index_t total = par::exclusive_scan_inplace(ex, std::span<index_t>(off));
            if (total == 0) break;
            T.nodes.resize(static_cast<std::size_t>(le) + total);
            par::for_range(ex, m, kNodeGrain, [&](std::int64_t lo, std::int64_t hi) {
                std::array<index_t, 5> s{};
                for (std::int64_t i = lo; i < hi; ++i) {
                    Node &nd = T.nodes[lb + i];
                    if (!detail::splits(nd, T.leaf_cap)) continue;
                    detail::split4(code, nd.begin, nd.end, l, s);
                    index_t c = le + off[i];
                    nd.child = c;
                    for (int q = 0; q < 4; ++q) {
                        if (s[q + 1] == s[q]) continue;
                        Node &ch = T.nodes[c++];
                        ch.begin = s[q];
                        ch.end = s[q + 1];
                        ch.level = static_cast<std::int16_t>(l + 1);
                    }
                    nd.nchild = static_cast<std::int16_t>(c - nd.child);
                }
            });
            T.level_begin.push_back(le + total);
        }
        if (times) times->topology = timer.lap();
    }

    template<par::Executor E>
    void centers_of_mass(E &ex, QuadTree &T) {
        constexpr std::int64_t kNodeGrain = 256;
        for (int l = T.depth() - 1; l >= 0; --l) {
            const index_t lb = T.level_begin[l];
            const std::int64_t m = T.level_begin[l + 1] - lb;
            par::for_range(ex, m, kNodeGrain, [&](std::int64_t lo, std::int64_t hi) {
                for (std::int64_t i = lo; i < hi; ++i) {
                    Node &nd = T.nodes[lb + i];
                    double sx = 0, sy = 0;
                    if (nd.nchild == 0) {
                        for (index_t s = nd.begin; s < nd.end; ++s) {
                            sx += T.xs[s];
                            sy += T.ys[s];
                        }
                    } else {
                        for (index_t c = nd.child; c < nd.child + nd.nchild; ++c) {
                            const Node &ch = T.nodes[c];
                            sx += ch.count() * ch.cx;
                            sy += ch.count() * ch.cy;
                        }
                    }
                    const double inv = 1.0 / nd.count();
                    nd.cx = sx * inv;
                    nd.cy = sy * inv;
                }
            });
        }
    }

    // Walk for the points at sorted positions [s0, s1). Consecutive sorted
    // points are close in the plane, so they visit almost the same cells: walking
    // in this order keeps the cells in cache.
    // F (2n, indexed by point id) gets the unnormalized repulsion,
    // z[i] = sum_{j != i} (1 + d_ij^2)^{-1} as seen by the tree, and, if
    // `visits` is not empty, visits[i] = number of cells the walk touched.
    inline void bh_walk_points(const QuadTree &T, double theta, std::span<double> F,
                               std::span<double> z, std::span<std::int32_t> visits,
                               index_t s0, index_t s1) {
        const double th2 = theta * theta;
        const Node *__restrict nodes = T.nodes.data();
        const double *__restrict xs = T.xs.data();
        const double *__restrict ys = T.ys.data();
        const bool count = !visits.empty();
        // Each level pushes at most 4 cells and pops one: 3 * depth + 4 is enough.
        constexpr int kStack = 3 * (QuadTree::kMaxDepth + 1) + 4;
        index_t stack[kStack];
        for (index_t s = s0; s < s1; ++s) {
            const double px = xs[s], py = ys[s];
            double fx = 0, fy = 0, zz = 0;
            std::int32_t touched = 0;
            int sp = 0;
            stack[sp++] = 0;
            while (sp > 0) {
                const Node &nd = nodes[stack[--sp]];
                ++touched;
                const double dx = px - nd.cx, dy = py - nd.cy;
                const double d2 = dx * dx + dy * dy;
                const bool mine = nd.begin <= s && s < nd.end;
                if (!mine && T.diag2[nd.level] < th2 * d2) {
                    // The whole cell acts as N points at its center of mass.
                    const double q = 1.0 / (1.0 + d2);
                    const double N = nd.count();
                    zz += N * q;
                    const double w = N * q * q;
                    fx += w * dx;
                    fy += w * dy;
                } else if (nd.nchild == 0) {
                    for (index_t t = nd.begin; t < nd.end; ++t) {
                        if (t == s) continue;
                        const double ex = px - xs[t], ey = py - ys[t];
                        const double q = 1.0 / (1.0 + ex * ex + ey * ey);
                        zz += q;
                        fx += q * q * ex;
                        fy += q * q * ey;
                    }
                } else {
                    for (index_t c = nd.child + nd.nchild - 1; c >= nd.child; --c) stack[sp++] = c;
                }
            }
            const index_t i = T.perm[s];
            F[xy(i)] = fx;
            F[xy(i) + 1] = fy;
            z[i] = zz;
            if (count) visits[i] = touched;
        }
    }
} // namespace tsne
