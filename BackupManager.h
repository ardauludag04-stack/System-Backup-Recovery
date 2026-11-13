#pragma once



#include <filesystem>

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
    };
};

