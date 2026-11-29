// thread_pool.hpp -- a fixed team of Pthreads that runs one job at a time.
//
// The team is created once (outside every timed region) and reused by every
// parallel loop: the tree build alone runs ~60 loops, and creating threads
// for each would cost more than some of the loops themselves.
//
// run(f) calls f(w) on every worker w in [0, size()), the calling thread
// being worker 0, and returns when all are done. Two barriers delimit a job:
// the workers wait at `start_` for the next job and at `done_` for the end
// of the current one. The job is published before the start barrier and read
// after it, so the barrier's memory synchronization makes it visible.
//
// for_blocks(nb, f) is the loop the rest of the program uses: the workers
// claim block indices from a shared atomic counter (dynamic self-scheduling
// with chunk 1), so a slow block never holds up the others.
#pragma once

#include <pthread.h>
#include <sched.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace tsne {
    class ThreadPool {
    public:
        // threads <= 0: all hardware threads. Set TSNE_PIN=1 to pin worker w to
        // CPU w (useful against migrations on a noisy machine).
        explicit ThreadPool(int threads) {
            size_ = threads > 0 ? threads : static_cast<int>(std::thread::hardware_concurrency());
            if (size_ < 1) size_ = 1;
            const char *pin_env = std::getenv("TSNE_PIN");
            pin_ = pin_env != nullptr && std::strcmp(pin_env, "0") != 0;
            check(pthread_barrier_init(&start_, nullptr, static_cast<unsigned>(size_)), "barrier");
            check(pthread_barrier_init(&done_, nullptr, static_cast<unsigned>(size_)), "barrier");
            if (pin_) pin(pthread_self(), 0);
            threads_.resize(static_cast<std::size_t>(size_ - 1));
            args_.resize(static_cast<std::size_t>(size_ - 1));
            for (int w = 1; w < size_; ++w) {
                args_[w - 1] = {this, w};
                check(pthread_create(&threads_[w - 1], nullptr, &ThreadPool::main_of, &args_[w - 1]),
                      "pthread_create");
                if (pin_) pin(threads_[w - 1], w);
            }
        }

        ThreadPool(const ThreadPool &) = delete;

        ThreadPool &operator=(const ThreadPool &) = delete;

        ~ThreadPool() {
            stop_ = true;
            pthread_barrier_wait(&start_); // release the workers to see stop_
            for (auto &t: threads_) pthread_join(t, nullptr);
            pthread_barrier_destroy(&start_);
            pthread_barrier_destroy(&done_);
        }

        [[nodiscard]] int size() const { return size_; }

        template<class F>
        void run(F &&f) {
            if (size_ == 1) {
                f(0);
                return;
            }
            using Fn = std::remove_reference_t<F>;
            job_ctx_ = const_cast<void *>(static_cast<const void *>(&f));
            job_fn_ = [](void *ctx, int w) { (*static_cast<Fn *>(ctx))(w); };
            pthread_barrier_wait(&start_);
            job_fn_(job_ctx_, 0);
            pthread_barrier_wait(&done_);
        }

        template<class F>
        void for_blocks(std::int64_t nb, F &&f) {
            if (nb <= 0) return;
            if (nb == 1 || size_ == 1) {
                for (std::int64_t b = 0; b < nb; ++b) f(b);
                return;
            }
            std::atomic<std::int64_t> next{0};
            run([&](int /*w*/) {
                for (std::int64_t b = next.fetch_add(1, std::memory_order_relaxed); b < nb;
                     b = next.fetch_add(1, std::memory_order_relaxed))
                    f(b);
            });
        }

    private:
        struct Arg {
            ThreadPool *pool;
            int w;
        };

        static void *main_of(void *p) {
            auto *a = static_cast<Arg *>(p);
            ThreadPool &tp = *a->pool;
            for (;;) {
                pthread_barrier_wait(&tp.start_);
                if (tp.stop_) return nullptr;
                tp.job_fn_(tp.job_ctx_, a->w);
                pthread_barrier_wait(&tp.done_);
            }
        }

        static void check(int rc, const char *what) {
            if (rc != 0) throw std::runtime_error(std::string(what) + ": " + std::strerror(rc));
        }

        static void pin(pthread_t t, int w) {
            cpu_set_t set;
            CPU_ZERO(&set);
            CPU_SET(static_cast<unsigned>(w) % CPU_SETSIZE, &set);
            pthread_setaffinity_np(t, sizeof set, &set);
        }

        int size_ = 1;
        bool pin_ = false;
        std::vector<pthread_t> threads_;
        std::vector<Arg> args_;
        pthread_barrier_t start_{}, done_{};
        void *job_ctx_ = nullptr;

        void (*job_fn_)(void *, int) = nullptr;

        // Written by the main thread before the start barrier, read after it.
        bool stop_ = false;
    };
} // namespace tsne
