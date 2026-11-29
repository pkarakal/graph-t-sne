// cilk.cpp -- the tsne_cilk program; the backend is in cilk.hpp.
#include <unistd.h>

#include <cstdlib>
#include <cstring>
#include <string>

#include "backends/cilk.hpp"

namespace {
    // The value of -t/--threads, or 0.
    int requested_threads(int argc, char **argv) {
        for (int i = 1; i < argc; ++i) {
            const char *a = argv[i];
            if ((!std::strcmp(a, "-t") || !std::strcmp(a, "--threads")) && i + 1 < argc)
                return std::atoi(argv[i + 1]);
            if (!std::strncmp(a, "--threads=", 10)) return std::atoi(a + 10);
        }
        return 0;
    }
} // namespace

int main(int argc, char **argv) {
    // The runtime has already started (and read CILK_NWORKERS) before main, so
    // to honour --threads we re-execute ourselves once with it set.
    if (const int p = requested_threads(argc, argv); p > 0) {
        const char *cur = std::getenv("CILK_NWORKERS");
        const std::string want = std::to_string(p);
        if (!cur || want != cur) {
            setenv("CILK_NWORKERS", want.c_str(), 1);
            execv("/proc/self/exe", argv);
            // exec failed: continue with whatever the runtime has.
        }
    }
    return tsne::run<tsne::OpenCilk>(argc, argv);
}
