#pragma once



#include <filesystem>
#include <cstddef>
#include <functional>
#include <string>
#include "src/scheduling/SchedulingManager.h"

using namespace std;

namespace Backup
{
    using ProgressCallback = std::function<void(std::size_t completed, std::size_t total)>;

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
            std::size_t workers, Scheduling::Policy policy,
            ProgressCallback progress = {}, std::string* error = nullptr);
    };
};

