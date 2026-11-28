#pragma once

#include <cstdint>
#include <vector>

namespace Scheduling
{
    enum class Policy { FCFS, Priority };
    struct Job { std::uint64_t sequence; int priority; };
    std::vector<Job> order(std::vector<Job> jobs, Policy policy);
}
