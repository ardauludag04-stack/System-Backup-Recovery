#include "SchedulingManager.h"
#include <algorithm>

namespace Scheduling
{
    std::vector<Job> order(std::vector<Job> jobs, Policy policy)
    {
        std::stable_sort(jobs.begin(), jobs.end(), [policy](const Job& a, const Job& b)
        {
            if (policy == Policy::Priority && a.priority != b.priority) return a.priority > b.priority;
            return a.sequence < b.sequence;
        });
        return jobs;
    }
}
