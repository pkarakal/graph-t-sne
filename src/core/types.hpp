// types.hpp -- the data the program works on.
//
// Index types: node ids fit in 32 bits (we may be asked for graphs of about
// a million nodes; 2^31 is far away), but the number of nonzeros of a graph
// like coPapersDBLP (30.5M) times small factors can approach 2^31, so row
// pointers are 64 bits. Using 32-bit column indices halves the index traffic
// of the sparse product, which is memory bound.
#pragma once

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace tsne {
    using index_t = std::int32_t; // node id
    using offset_t = std::int64_t; // position in the nonzeros

    // Compressed sparse rows. The input W is symmetric, so the CSC arrays of the
    // .mat file are read as CSR directly (column j == row j).
    struct Csr {
        index_t n = 0;
        std::vector<offset_t> rowptr; // n + 1
        std::vector<index_t> col; // nnz, sorted within each row
        std::vector<double> val; // nnz

        [[nodiscard]] offset_t nnz() const { return rowptr.empty() ? 0 : rowptr.back(); }
        [[nodiscard]] offset_t degree(index_t i) const { return rowptr[i + 1] - rowptr[i]; }
    };

    struct Graph {
        Csr W;
        std::vector<std::int64_t> label; // for pictures only
    };

    // Position of point i in an interleaved (x, y) array, computed in 64 bits:
    // 2 * i in index_t would overflow for i >= 2^30.
    template<std::integral I>
    constexpr std::size_t xy(I i) { return 2 * static_cast<std::size_t>(i); }

    // Points of the embedding, interleaved: point i is (Y[2i], Y[2i+1]). This is
    // the layout of the 2 x n MATLAB matrix Y0 and of the outputs.
    struct State {
        index_t n = 0;
        std::vector<double> Y;
        double u = 10.0;
        double theta = 0.5;
    };

    struct Reference {
        index_t n = 0;
        std::vector<double> beta, Fattr, Frep;
        double Z = 0.0;
    };

    // Everything one run produces (also what is written to the output file).
    struct Results {
        std::vector<double> beta; // n
        std::vector<double> Fattr; // 2n, interleaved
        std::vector<double> Frep; // 2n, interleaved, already divided by Z
        std::vector<double> grad; // 2n, 4 (Fattr - Frep)
        double Z = 0.0;
    };
} // namespace tsne
