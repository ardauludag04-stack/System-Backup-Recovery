#include <iostream>
#include "RecoveryManager.h"
#include "../system/FileManager.h"
#include "../integrity/IntegrityManager.h"
#include <filesystem>
#include <stdexcept>
#include <vector>

using namespace std;

namespace Recovery
{
    bool restoreBackup(const filesystem::path& backup, const filesystem::path& destination)
    {
        if (!filesystem::is_directory(backup)) return false;
        try
        {
            if (System::pathsOverlap(backup, destination)) return false;
            filesystem::create_directories(destination);
            std::vector<std::pair<filesystem::path, filesystem::path>> directories;
            directories.emplace_back(backup, destination);
            for (const auto& entry : filesystem::recursive_directory_iterator(backup))
            {
                if (entry.is_symlink()) continue;
                const auto relative = filesystem::relative(entry.path(), backup);
                const auto target = destination / relative;
                if (entry.is_directory())
                {
                    filesystem::create_directories(target);
                    directories.emplace_back(entry.path(), target);
                }
                else if (entry.is_regular_file())
                {
                    filesystem::create_directories(target.parent_path());
                    System::copyFileAtomically(entry.path(), target);
                }
            }
            for (const auto& [sourceDirectory, targetDirectory] : directories)
                filesystem::last_write_time(targetDirectory, filesystem::last_write_time(sourceDirectory));
            // A completed copy is not sufficient: confirm every backup file is now
            // present and has the same SHA-256 digest at the restore destination.
            const auto verification = Integrity::IntegrityManager::verify(backup, destination);
            for (const auto& file : verification.files)
                if (file.status != Integrity::FileStatus::Match &&
                    file.status != Integrity::FileStatus::Extra)
                    return false;
            return true;
        }
        catch (const std::exception&) { return false; }
    }
}

void RestoreBackup()
{
    std::string backup, destination;
    std::cout << "Backup folder: ";
    if (!std::getline(std::cin >> std::ws, backup)) return;
    std::cout << "Restore destination: ";
    if (!std::getline(std::cin, destination)) return;
    const bool result = Recovery::restoreBackup(backup, destination);
    std::cout << (result ? "Restore completed.\n" : "Restore failed. Check the paths and permissions.\n");
}
