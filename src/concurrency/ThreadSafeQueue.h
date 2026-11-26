#pragma once

#include <condition_variable>
#include <mutex>
#include <queue>
#include <utility>

namespace Concurrency
{
    template<class T>
    class ThreadSafeQueue
    {
    public:
        bool push(T value)
        {
            { std::lock_guard lock(mutex_); if (closed_) return false; queue_.push(std::move(value)); }
            ready_.notify_one();
            return true;
        }
        bool waitPop(T& value)
        {
            std::unique_lock lock(mutex_);
            ready_.wait(lock, [this] { return closed_ || !queue_.empty(); });
            if (queue_.empty()) return false;
            value = std::move(queue_.front());
            queue_.pop();
            return true;
        }
        void close()
        {
            { std::lock_guard lock(mutex_); closed_ = true; }
            ready_.notify_all();
        }
    private:
        std::queue<T> queue_;
        std::mutex mutex_;
        std::condition_variable ready_;
        bool closed_ = false;
    };
}
