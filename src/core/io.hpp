// io.hpp -- read the homework data, write the results.
//
// The .mat files are MATLAB v7.3, which is HDF5 with a 512-byte header, so
// we read them with the HDF5 C library directly (no matio needed). The
// results are written the same way, with a MATLAB header, so that MATLAB's
// load(), matio, and h5py can all read them.
#pragma once

#include <map>
#include <string>

#include "core/types.hpp"

namespace tsne::io {
    // base is e.g. "data/k49_norm_10NN"; the files are base + {"", "-Y0",
    // "-ref"} + ".mat". All throw std::runtime_error on failure.
    Graph read_graph(const std::string &base);

    State read_state(const std::string &base);

    Reference read_reference(const std::string &base);

    bool reference_exists(const std::string &base);

    // Writes beta (n), Fattr, Frep, grad (n x 2, like Y0) and Z, plus string
    // attributes in `meta` on the root group (backend, threads, theta, ...).
    void write_results(const std::string &path, const Results &r,
                       const std::map<std::string, std::string> &meta);

    // Reads back a file written by write_results (for tsne_compare).
    Results read_results(const std::string &path);
} // namespace tsne::io
