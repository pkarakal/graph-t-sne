// report.hpp -- errors against the reference, timing tables, CSV output.
#pragma once

#include <cstdint>
#include <cstdio>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace tsne {
    // max |x - ref| / max |ref|  (the metric of the assignment)
    double max_rel_error(std::span<const double> x, std::span<const double> ref);

    double max_abs_error(std::span<const double> x, std::span<const double> ref);

    // Timings of every phase, in the order they were first recorded.
    class PhaseTimes {
    public:
        void add(const std::string &phase, double seconds);

        [[nodiscard]] const std::vector<std::pair<std::string, std::vector<double> > > &all() const {
            return t_;
        }

        [[nodiscard]] double min(const std::string &phase) const;

        [[nodiscard]] double median(const std::string &phase) const;

        void print(std::FILE *out) const;

    private:
        std::vector<std::pair<std::string, std::vector<double> > > t_;
    };

    struct RunInfo {
        std::string graph, backend;
        int threads = 1;
        std::int64_t n = 0, nnz = 0;
        int leaf = 0;
        double theta = 0;
        std::int64_t point_grain = 0, row_chunk = 0;
    };

    // Appends rows graph,backend,threads,n,nnz,leaf,theta,point_grain,
    // row_chunk,metric,rep,value;
    // writes the header first if the file is new or empty. A metric is a phase
    // (value in seconds; a sub-phase is named parent/child) or one of
    // cells_per_point, err_beta, err_fattr, err_frep, err_z (and _direct).
    void append_csv(const std::string &path, const RunInfo &info, const PhaseTimes &t);
} // namespace tsne
