#include "ConcurrencyManager.h"
#include "ThreadSafeQueue.h"

#include <atomic>
#include <algorithm>
#include <exception>
#include <mutex>
#include <stdexcept>
#include <thread>

namespace Concurrency
{
    RunResult ConcurrencyManager::run(std::vector<Task> tasks, std::size_t workers, Scheduling::Policy policy)
    {
        RunResult result;
        if (tasks.empty()) return result;
        if (workers == 0) workers = 1;
        std::stable_sort(tasks.begin(), tasks.end(), [policy](const Task& a, const Task& b)
        {
            if (policy == Scheduling::Policy::Priority && a.job.priority != b.job.priority)
                return a.job.priority > b.job.priority;
            return a.job.sequence < b.job.sequence;
        });
        ThreadSafeQueue<Task> queue;
        std::atomic_size_t completed{0};
        std::mutex errorsMutex;
        std::vector<std::thread> pool;
        const auto count = std::min(workers, tasks.size());
        pool.reserve(count);
        try
        {
            for (std::size_t i = 0; i < count; ++i)
            {
                pool.emplace_back([&]
                {
                    Task task;
                    while (queue.waitPop(task))
                    {
                        try { task.action(); ++completed; }
                        catch (const std::exception& error) { std::lock_guard lock(errorsMutex); result.errors.push_back(error.what()); }
                        catch (...) { std::lock_guard lock(errorsMutex); result.errors.emplace_back("Unknown worker error"); }
                    }
                });
            }
        }
        catch (...)
        {
            queue.close();
            for (auto& worker : pool) if (worker.joinable()) worker.join();
            throw;
        }
        try
        {
            // The calling thread is the producer while consumers are already waiting on the queue.
            for (auto& task : tasks)
                if (!queue.push(std::move(task))) throw std::runtime_error("Task queue is closed");
        }
        catch (...)
        {
            queue.close();
            for (auto& worker : pool) if (worker.joinable()) worker.join();
            throw;
        }
        queue.close();
        for (auto& worker : pool) if (worker.joinable()) worker.join();
        result.completed = completed.load();
        return result;
    }
}
