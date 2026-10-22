#include "BackupManager.h"
#include "FileScanner.h"
#include <filesystem>
#include <iostream>
#include <exception>
#include <algorithm>
#include <system_error>

using namespace std;

namespace Backup
{
    // Kaynak ve hedef klasorlerin cakisip cakismadigini kontrol eder.
    static bool pathsOverlap(
        const filesystem::path& first,
        const filesystem::path& second)
    {
        filesystem::path a = filesystem::weakly_canonical(first);
        filesystem::path b = filesystem::weakly_canonical(second);

        auto aIt = a.begin();
        auto bIt = b.begin();

        while (aIt != a.end() && bIt != b.end())
        {
            if (*aIt != *bIt)
            {
                break;
            }

            ++aIt;
            ++bIt;
        }

        // Ilk yol ikinci yolun ust klasoru veya aynisi mi?
        if (aIt == a.end())
        {
            return true;
        }

        aIt = a.begin();
        bIt = b.begin();

        while (aIt != a.end() && bIt != b.end())
        {
            if (*aIt != *bIt)
            {
                break;
            }

            ++aIt;
            ++bIt;
        }

        // Ikinci yol ilk yolun ust klasoru veya aynisi mi?
        return bIt == b.end();
    }


    // FULL BACKUP
    bool BackupManager::createFullBackup(
        const filesystem::path& source,
        const filesystem::path& destination)
    {
        try
        {
            if (!filesystem::exists(source) ||
                !filesystem::is_directory(source))
            {
                cout << "Error: Source folder does not exist!"
                    << endl;

                return false;
            }

            if (pathsOverlap(source, destination))
            {
                cout << "Error: Source and destination "
                    << "must be separate folders."
                    << endl;

                return false;
            }

            filesystem::create_directories(destination);

            bool allFilesCopied = true;

            FileScanner::scan(
                source,
                [&](const filesystem::path& file)
                {
                    try
                    {
                        filesystem::path relativePath =
                            filesystem::relative(file, source);

                        filesystem::path target =
                            destination / relativePath;

                        filesystem::create_directories(
                            target.parent_path()
                        );

                        filesystem::copy_file(
                            file,
                            target,
                            filesystem::copy_options::overwrite_existing
                        );

                        cout << "Copied: "
                            << relativePath.string()
                            << endl;
                    }
                    catch (const exception& e)
                    {
                        allFilesCopied = false;

                        cout << "Failed to copy: "
                            << file.string() << endl;

                        cout << "Reason: "
                            << e.what() << endl;
                    }
                }
            );

            if (!allFilesCopied)
            {
                cout << "Full backup completed with errors."
                    << endl;

                return false;
            }

            return true;
        }
        catch (const exception& e)
        {
            cout << "Full backup error: "
                << e.what() << endl;

            return false;
        }
    }


    // INCREMENTAL BACKUP
    bool BackupManager::createIncrementalBackup(
        const filesystem::path& source,
        const filesystem::path& destination)
    {
        try
        {
            if (!filesystem::exists(source) ||
                !filesystem::is_directory(source))
            {
                cout << "Error: Source folder does not exist!"
                    << endl;

                return false;
            }

            if (pathsOverlap(source, destination))
            {
                cout << "Error: Source and destination "
                    << "must be separate folders."
                    << endl;

                return false;
            }

            filesystem::create_directories(destination);

            bool allFilesCopied = true;

            FileScanner::scan(
                source,
                [&](const filesystem::path& file)
                {
                    try
                    {
                        filesystem::path relativePath =
                            filesystem::relative(file, source);

                        filesystem::path target =
                            destination / relativePath;

                        filesystem::create_directories(
                            target.parent_path()
                        );

                        bool shouldCopy =
                            !filesystem::exists(target);

                        if (!shouldCopy)
                        {
                            auto sourceSize =
                                filesystem::file_size(file);

                            auto targetSize =
                                filesystem::file_size(target);

                            auto sourceTime =
                                filesystem::last_write_time(file);

                            auto targetTime =
                                filesystem::last_write_time(target);

                            shouldCopy =
                                sourceSize != targetSize ||
                                sourceTime != targetTime;
                        }

                        if (shouldCopy)
                        {
                            filesystem::copy_file(
                                file,
                                target,
                                filesystem::copy_options::overwrite_existing
                            );

                            cout << "Copied: "
                                << relativePath.string()
                                << endl;
                        }
                        else
                        {
                            cout << "Skipped: "
                                << relativePath.string()
                                << endl;
                        }
                    }
                    catch (const exception& e)
                    {
                        allFilesCopied = false;

                        cout << "Failed to process: "
                            << file.string() << endl;

                        cout << "Reason: "
                            << e.what() << endl;
                    }
                }
            );

            if (!allFilesCopied)
            {
                cout << "Incremental backup completed with errors."
                    << endl;

                return false;
            }

            return true;
        }
        catch (const exception& e)
        {
            cout << "Incremental backup error: "
                << e.what() << endl;

            return false;
        }
    }
}