#pragma once



#include <filesystem>
#include <cstddef>
#include "src/scheduling/SchedulingManager.h"

using namespace std;

namespace Backup
{
    class BackupManager
    {
    public:
        static bool createFullBackup(
            const filesystem::path& source,
            const filesystem::path& destination
        );
        static bool createIncrementalBackup(
            const filesystem::path& source,
            const filesystem::path& destination
        );
        static bool createConcurrentBackups(
            const filesystem::path& source,
            const filesystem::path& fullDestination,
            const filesystem::path& incrementalDestination
        );
        static bool createBackupConcurrent(const std::filesystem::path& source,
            const std::filesystem::path& destination, bool incremental,
            std::size_t workers, Scheduling::Policy policy);
    };
};

