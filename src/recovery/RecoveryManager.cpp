#include <iostream>
#include "RecoveryManager.h"
#include "../system/FileManager.h"
#include <filesystem>
#include <stdexcept>

using namespace std;

namespace Recovery
{
    bool restoreBackup(const filesystem::path& backup, const filesystem::path& destination)
    {
        if (!filesystem::is_directory(backup)) return false;
        try
        {
            filesystem::create_directories(destination);
            for (const auto& entry : filesystem::recursive_directory_iterator(backup))
            {
                if (!entry.is_regular_file()) continue;
                const auto relative = filesystem::relative(entry.path(), backup);
                const auto target = destination / relative;
                filesystem::create_directories(target.parent_path());
                filesystem::copy_file(entry.path(), target, filesystem::copy_options::overwrite_existing);
                filesystem::last_write_time(target, entry.last_write_time());
            }
            return true;
        }
        catch (const filesystem::filesystem_error&) { return false; }
    }
}

void RestoreBackup()
{
    cout << "\nStarting Recovery...\n";

    bool result = CopyFile(
        "Backups/example_backup.txt",
        "example.txt"
    );

    if (result)
    {
        cout << "Backup restored successfully.\n";
    }
    else
    {
        cout << "Recovery failed.\n";
    }
}
