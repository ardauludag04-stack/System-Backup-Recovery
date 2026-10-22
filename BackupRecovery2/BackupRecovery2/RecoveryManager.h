#pragma once

#include <filesystem>

namespace Recovery
{
    class RecoveryManager
    {
    public:

        static bool restoreBackup(
            const std::filesystem::path& backup,
            const std::filesystem::path& destination
        );

    };
}
