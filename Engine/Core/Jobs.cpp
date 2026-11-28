#include "Core/Jobs.hpp"

#include "Core/Log.hpp"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <memory>
#include <mutex>
#include <pthread.h>
#include <thread>
#include <vector>

namespace molten::jobs {

namespace {

/// One run of forEach, as the threads see it: the work, which pieces of it are still to be
/// taken, and how many are done. Handed to the pool as a shared pointer, so that a thread which
/// is still looking at it cannot be left holding something the caller's stack has taken back.
struct Batch {
    const Work* work = nullptr;
    size_t count = 0;
    size_t pieces = 1;
    std::atomic<size_t> taken{0};

    std::mutex mutex;
    std::condition_variable allDone;
    size_t done = 0;                     // under `mutex`

    /// Takes the next piece and runs it. False when there are none left to take.
    bool runOne() {
        const size_t piece = taken.fetch_add(1, std::memory_order_relaxed);
        if (piece >= pieces) return false;
        const size_t share = (count + pieces - 1) / pieces;
        const size_t from = piece * share;
        const size_t to = std::min(count, from + share);
        if (from < to) {
            // A job that threw would otherwise end the program from a thread nobody is watching.
            try {
                (*work)(from, to);
            } catch (const std::exception& error) {
                logError("a job threw: %s", error.what());
            } catch (...) {
                logError("a job threw");
            }
        }
        {
            std::lock_guard<std::mutex> held(mutex);
            done++;
            if (done < pieces) return true;
        }
        allDone.notify_all();
        return true;
    }

    void waitForTheRest() {
        std::unique_lock<std::mutex> held(mutex);
        allDone.wait(held, [this] { return done >= pieces; });
    }
};

class Pool {
public:
    Pool() {
        const unsigned cores = std::max(1u, std::thread::hardware_concurrency());
        const unsigned wanted = std::min(cores > 1 ? cores - 1 : 0u, 15u);      // the asking thread is the last one
        for (unsigned i = 0; i < wanted; i++) {
            threads_.emplace_back([this, i] {
                char name[24];
                std::snprintf(name, sizeof(name), "molten jobs %u", i + 1);
                pthread_setname_np(name);
                work();
            });
        }
    }

    ~Pool() { stop(); }

    void stop() {
        {
            std::lock_guard<std::mutex> held(mutex_);
            stopping_ = true;
        }
        wake_.notify_all();
        for (std::thread& thread : threads_) {
            if (thread.joinable()) thread.join();
        }
        threads_.clear();
    }

    int width() const { return int(threads_.size()) + 1; }
    int busy() const { return busy_.load(std::memory_order_relaxed); }

    /// True on one of the pool's own threads: a job that asks for a job runs it where it stands,
    /// which keeps the pool from waiting on itself.
    static bool isWorker() { return onAWorker(); }

    /// Hands the batch to the threads, works on it too, and returns when all of it is done.
    /// False if the pool already has one: the pool holds one batch at a time, and the caller
    /// runs its own work rather than wait for somebody else's (see forEach).
    bool run(const std::shared_ptr<Batch>& batch) {
        {
            std::lock_guard<std::mutex> held(mutex_);
            if (batch_) return false;
            batch_ = batch;
            round_++;
        }
        wake_.notify_all();
        while (batch->runOne()) {
        }
        batch->waitForTheRest();
        {
            std::lock_guard<std::mutex> held(mutex_);
            batch_.reset();
        }
        return true;
    }

private:
    static bool& onAWorker() {
        static thread_local bool is = false;
        return is;
    }

    void work() {
        onAWorker() = true;
        uint64_t seen = 0;
        for (;;) {
            std::shared_ptr<Batch> batch;
            {
                std::unique_lock<std::mutex> held(mutex_);
                wake_.wait(held, [&] { return stopping_ || (batch_ && round_ != seen); });
                if (stopping_) return;
                batch = batch_;                 // a copy: it lives as long as this thread looks at it
                seen = round_;
            }
            if (!batch) continue;
            busy_.fetch_add(1, std::memory_order_relaxed);
            while (batch->runOne()) {
            }
            busy_.fetch_sub(1, std::memory_order_relaxed);
        }
    }

    std::vector<std::thread> threads_;
    mutable std::mutex mutex_;
    std::condition_variable wake_;
    std::shared_ptr<Batch> batch_;
    uint64_t round_ = 0;
    bool stopping_ = false;
    std::atomic<int> busy_{0};
};

std::unique_ptr<Pool>& thePool() {
    static std::unique_ptr<Pool> pool = std::make_unique<Pool>();
    return pool;
}

}  // namespace

int width() {
    const std::unique_ptr<Pool>& pool = thePool();
    return pool ? pool->width() : 1;
}

int busy() {
    const std::unique_ptr<Pool>& pool = thePool();
    return pool ? pool->busy() : 0;
}

void shutDown() {
    std::unique_ptr<Pool>& pool = thePool();
    if (pool) pool->stop();
    pool.reset();
}

void forEach(size_t count, size_t grain, const Work& work) {
    if (count == 0 || !work) return;
    const std::unique_ptr<Pool>& pool = thePool();
    const size_t most = pool ? size_t(pool->width()) : 1;
    // As many pieces as there are cores, and never one smaller than the caller thinks worth a core.
    const size_t pieces = grain > 0 ? std::min(most, count / grain) : std::min(most, count);
    if (pieces <= 1 || !pool || Pool::isWorker()) {
        work(0, count);
        return;
    }
    std::shared_ptr<Batch> batch = std::make_shared<Batch>();
    batch->work = &work;
    batch->count = count;
    batch->pieces = pieces;
    if (!pool->run(batch)) work(0, count);          // the pool is busy with another: do it here
}

}  // namespace molten::jobs
