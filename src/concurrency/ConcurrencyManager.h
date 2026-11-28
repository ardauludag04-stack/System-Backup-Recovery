#pragma once

#include "../scheduling/SchedulingManager.h"
#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace Concurrency
{
    struct Task { Scheduling::Job job; std::function<void()> action; };
    struct RunResult { std::size_t completed = 0; std::vector<std::string> errors; bool ok() const { return errors.empty(); } };
    class ConcurrencyManager
    {
    public:
        static RunResult run(std::vector<Task> tasks, std::size_t workers, Scheduling::Policy policy);
    };
}
