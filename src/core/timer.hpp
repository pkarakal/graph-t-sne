// timer.hpp -- wall-clock timing.
#pragma once

#include <chrono>

namespace tsne {
    class Timer {
    public:
        using clock = std::chrono::steady_clock;

        Timer() : t0_(clock::now()) {
        }

        // Seconds since construction or the previous lap().
        double lap() {
            const auto t = clock::now();
            const double s = std::chrono::duration<double>(t - t0_).count();
            t0_ = t;
            return s;
        }

        [[nodiscard]] double peek() const {
            return std::chrono::duration<double>(clock::now() - t0_).count();
        }

    private:
        clock::time_point t0_;
    };
} // namespace tsne
