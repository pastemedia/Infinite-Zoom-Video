#pragma once
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdlib>
#include <exception>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace oz {

namespace detail {

class RenderPool {
    std::vector<std::thread> threads;
    std::mutex callMutex;
    std::mutex mutex;
    std::condition_variable wake;
    std::condition_variable done;
    bool stopping = false;
    uint64_t generation = 0;
    int active = 0;
    int chunks = 0;
    std::function<void(int)> task;
    std::exception_ptr firstError;

    void workerLoop(int id) {
        uint64_t seen = 0;
        while (true) {
            std::function<void(int)> current;
            int total = 0;
            {
                std::unique_lock lock(mutex);
                wake.wait(lock, [&] { return stopping || generation != seen; });
                if (stopping)
                    return;
                seen = generation;
                current = task;
                total = chunks;
            }
            if (id < total) {
                try {
                    current(id);
                } catch (...) {
                    std::scoped_lock lock(mutex);
                    if (!firstError)
                        firstError = std::current_exception();
                }
            }
            {
                std::scoped_lock lock(mutex);
                if (--active == 0)
                    done.notify_one();
            }
        }
    }

  public:
    RenderPool() {
        int hw = int(std::thread::hardware_concurrency());
        if (const char *env = std::getenv("OZ_RENDER_THREADS")) {
            int parsed = std::atoi(env);
            if (parsed >= 1)
                hw = parsed;
        }
        int count = std::clamp(hw, 1, 8);
        threads.reserve(size_t(count - 1));
        for (int i = 1; i < count; ++i)
            threads.emplace_back([this, i] { workerLoop(i); });
    }

    ~RenderPool() {
        {
            std::scoped_lock lock(mutex);
            stopping = true;
            wake.notify_all();
        }
        for (auto &t : threads)
            if (t.joinable())
                t.join();
    }

    int size() const { return int(threads.size()) + 1; }

    template <class Fn> void run(int count, Fn &&fn) {
        if (count <= 1 || threads.empty()) {
            for (int i = 0; i < count; ++i)
                fn(i);
            return;
        }
        static thread_local bool busy = false;
        if (busy) {
            for (int i = 0; i < count; ++i)
                fn(i);
            return;
        }
        std::unique_lock callLock(callMutex, std::try_to_lock);
        if (!callLock.owns_lock()) {
            for (int i = 0; i < count; ++i)
                fn(i);
            return;
        }
        busy = true;
        auto release = [&] { busy = false; };
        struct Guard {
            decltype(release) &f;
            ~Guard() { f(); }
        } guard{release};

        int workers = std::min(count, size());
        std::atomic<int> next{workers};
        auto wrapped = [&](int id) {
            fn(id);
            while (true) {
                int idx = next.fetch_add(1, std::memory_order_relaxed);
                if (idx >= count)
                    break;
                fn(idx);
            }
        };

        std::exception_ptr localError;
        {
            std::scoped_lock lock(mutex);
            task = wrapped;
            chunks = workers;
            active = int(threads.size());
            firstError = nullptr;
            ++generation;
        }
        wake.notify_all();

        try {
            wrapped(0);
        } catch (...) {
            localError = std::current_exception();
        }

        std::exception_ptr remoteError;
        {
            std::unique_lock lock(mutex);
            done.wait(lock, [&] { return active == 0; });
            remoteError = firstError;
            task = {};
        }
        if (localError)
            std::rethrow_exception(localError);
        if (remoteError)
            std::rethrow_exception(remoteError);
    }
};

inline RenderPool &renderPool() {
    static RenderPool pool;
    return pool;
}

} // namespace detail

inline int renderThreads() {
    return detail::renderPool().size();
}

template <class Fn> inline void parallelFor(int count, Fn &&fn) {
    detail::renderPool().run(count, std::forward<Fn>(fn));
}

template <class Fn>
inline void parallelRows(int first, int lastInclusive, int minRowsPerChunk, Fn &&fn) {
    int total = lastInclusive - first + 1;
    if (total <= 0)
        return;
    int maxChunks = renderThreads();
    if (maxChunks <= 1 || total < minRowsPerChunk * 2) {
        fn(first, lastInclusive);
        return;
    }
    int chunks = std::min(maxChunks, total / minRowsPerChunk);
    parallelFor(chunks, [&](int id) {
        int y0 = first + (total * id) / chunks;
        int y1 = first + (total * (id + 1)) / chunks - 1;
        if (y0 <= y1)
            fn(y0, y1);
    });
}

} // namespace oz
