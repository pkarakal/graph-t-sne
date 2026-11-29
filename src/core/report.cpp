// report.cpp -- see report.hpp.
#include "core/report.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <stdexcept>

namespace tsne {
    double max_abs_error(std::span<const double> x, std::span<const double> ref) {
        if (x.size() != ref.size()) throw std::runtime_error("size mismatch in error check");
        double e = 0;
        for (std::size_t i = 0; i < x.size(); ++i) e = std::max(e, std::abs(x[i] - ref[i]));
        return e;
    }

    double max_rel_error(std::span<const double> x, std::span<const double> ref) {
        double m = 0;
        for (double r: ref) m = std::max(m, std::abs(r));
        const double e = max_abs_error(x, ref);
        return m > 0 ? e / m : e;
    }

    void PhaseTimes::add(const std::string &phase, double seconds) {
        for (auto &[name, v]: t_)
            if (name == phase) {
                v.push_back(seconds);
                return;
            }
        t_.push_back({phase, {seconds}});
    }

    double PhaseTimes::min(const std::string &phase) const {
        for (const auto &[name, v]: t_)
            if (name == phase) return *std::min_element(v.begin(), v.end());
        return 0;
    }

    double PhaseTimes::median(const std::string &phase) const {
        for (const auto &[name, v]: t_)
            if (name == phase) {
                std::vector<double> s = v;
                std::sort(s.begin(), s.end());
                const std::size_t k = s.size() / 2;
                return s.size() % 2 ? s[k] : 0.5 * (s[k - 1] + s[k]);
            }
        return 0;
    }

    void PhaseTimes::print(std::FILE *out) const {
        std::fprintf(out, "  %-22s %12s %12s\n", "phase", "min [ms]", "median [ms]");
        for (const auto &[name, v]: t_) {
            const auto slash = name.find('/'); // sub-phase: indent, drop the parent
            const std::string label = slash == std::string::npos ? name : "  " + name.substr(slash + 1);
            std::fprintf(out, "  %-22s %12.3f %12.3f\n", label.c_str(), 1e3 * min(name),
                         1e3 * median(name));
        }
    }

    void append_csv(const std::string &path, const RunInfo &info, const PhaseTimes &t) {
        namespace fs = std::filesystem;
        if (auto dir = fs::path(path).parent_path(); !dir.empty()) fs::create_directories(dir);
        const bool header = !fs::exists(path) || fs::file_size(path) == 0;
        std::FILE *f = std::fopen(path.c_str(), "a");
        if (!f) throw std::runtime_error("cannot open " + path);
        if (header) std::fprintf(f, "graph,backend,threads,n,nnz,leaf,theta,point_grain,row_chunk,metric,rep,value\n");
        for (const auto &[name, v]: t.all())
            for (std::size_t r = 0; r < v.size(); ++r)
                std::fprintf(f, "%s,%s,%d,%lld,%lld,%d,%g,%lld,%lld,%s,%zu,%.9g\n", info.graph.c_str(),
                             info.backend.c_str(), info.threads, static_cast<long long>(info.n),
                             static_cast<long long>(info.nnz), info.leaf, info.theta,
                             static_cast<long long>(info.point_grain),
                             static_cast<long long>(info.row_chunk), name.c_str(), r,
                             v[r]);
        std::fclose(f);
    }
} // namespace tsne
