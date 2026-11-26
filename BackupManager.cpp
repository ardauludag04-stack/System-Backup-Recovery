#include "BackupManager.h"
#include "FileScanner.h"
#include "src/concurrency/ConcurrencyManager.h"

#include <iostream>
#include <exception>
#include <algorithm>
#include <system_error>
#include <atomic>
#include <mutex>
#include <thread>
#include <utility>
#include <fstream>
#include <chrono>
#include <limits>

using namespace std;

namespace Backup
{
    namespace
    {
        mutex logMutex;

        template <typename... Values>
        void log(Values&&... values)
        {
            lock_guard<mutex> lock(logMutex);
            (cout << ... << forward<Values>(values)) << endl;
        }
    }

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
                break;

            ++aIt;
            ++bIt;
        }

        // Ilk yol ikinci yolun ust klasoru veya aynisi mi?
        if (aIt == a.end())
            return true;

        aIt = a.begin();
        bIt = b.begin();

        while (aIt != a.end() && bIt != b.end())
        {
            if (*aIt != *bIt)
                break;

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
                log("Error: Source folder does not exist!");
                return false;
            }

            if (pathsOverlap(source, destination))
            {
                log("Error: Source and destination must be separate folders.");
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

                        filesystem::create_directories(target.parent_path());

                        filesystem::copy_file(
                            file,
                            target,
                            filesystem::copy_options::overwrite_existing
                        );

                        log("Copied: ", relativePath.string());
                    }
                    catch (const exception& e)
                    {
                        allFilesCopied = false;
                        log("Failed to copy: ", file.string());
                        log("Reason: ", e.what());
                    }
                }
            );

            if (!allFilesCopied)
            {
                log("Full backup completed with errors.");
                return false;
            }

            return true;
        }
        catch (const exception& e)
        {
            log("Full backup error: ", e.what());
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
            // Yedekleme suresini ve kopyalanan veri miktarini olcer.
            auto start = chrono::high_resolution_clock::now();
            int filesCopied = 0;
            uintmax_t totalBytes = 0;

            if (!filesystem::exists(source) ||
                !filesystem::is_directory(source))
            {
                log("Error: Source folder does not exist!");
                return false;
            }

            if (pathsOverlap(source, destination))
            {
                log("Error: Source and destination must be separate folders.");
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

                        filesystem::create_directories(target.parent_path());

                        bool shouldCopy = !filesystem::exists(target);

                        if (!shouldCopy)
                        {
                            auto sourceSize = filesystem::file_size(file);
                            auto targetSize = filesystem::file_size(target);

                            auto sourceTime = filesystem::last_write_time(file);
                            auto targetTime = filesystem::last_write_time(target);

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

                            // Kopyalanan dosya sayisini ve boyutunu hesapla.
                            ++filesCopied;
                            totalBytes += filesystem::file_size(file);

                            log("Copied: ", relativePath.string());
                        }
                        else
                        {
                            log("Skipped: ", relativePath.string());
                        }
                    }
                    catch (const exception& e)
                    {
                        allFilesCopied = false;
                        log("Failed to process: ", file.string());
                        log("Reason: ", e.what());
                    }
                }
            );

            if (!allFilesCopied)
            {
                log("Incremental backup completed with errors.");
                return false;
            }

            // Gecen sureyi milisaniye cinsinden hesapla.
            auto end = chrono::high_resolution_clock::now();
            auto duration =
                chrono::duration_cast<chrono::milliseconds>(end - start);

            // Yedekleme raporunu dosyaya ekle.
            ofstream report("backup_log.txt", ios::app);
            if (report.is_open())
            {
                report << "==========\\n";
                report << "Incremental Backup Finished\\n";
                report << "Files Copied: " << filesCopied << "\\n";
                report << "Size: " << totalBytes << " bytes\\n";
                report << "Time: " << duration.count() << " ms\\n";
                report << "Status: Success\\n\\n";
            }

            // Sonuclari ekranda da goster.
            log("===== Backup Report =====");
            log("Files Copied: ", filesCopied);
            log("Size: ", totalBytes, " bytes");
            log("Time: ", duration.count(), " ms");
            log("=========================");

            return true;
        }
        catch (const exception& e)
        {
            log("Incremental backup error: ", e.what());
            return false;
        }
    }

    // FULL ve INCREMENTAL yedeklemeleri ayni anda calistirir.
    bool BackupManager::createConcurrentBackups(
        const filesystem::path& source,
        const filesystem::path& fullDestination,
        const filesystem::path& incrementalDestination)
    {
        try
        {
            if (pathsOverlap(fullDestination, incrementalDestination))
            {
                log("Error: Full and incremental destinations must be separate folders.");
                return false;
            }

            atomic<bool> fullResult{ false };
            atomic<bool> incrementalResult{ false };

            thread fullBackup([&]()
            {
                fullResult = createFullBackup(source, fullDestination);
            });

            thread incrementalBackup([&]()
            {
                incrementalResult = createIncrementalBackup(
                    source,
                    incrementalDestination
                );
            });

            fullBackup.join();
            incrementalBackup.join();

            return fullResult && incrementalResult;
        }
        catch (const exception& e)
        {
            log("Concurrent backup error: ", e.what());
            return false;
        }
    }

    bool BackupManager::createBackupConcurrent(const filesystem::path& source,
        const filesystem::path& destination, bool incremental, size_t workers,
        Scheduling::Policy policy)
    {
        try
        {
            if (!filesystem::is_directory(source) || pathsOverlap(source, destination)) return false;
            filesystem::create_directories(destination);
            vector<Concurrency::Task> tasks;
            uint64_t sequence = 0;
            FileScanner::scan(source, [&](const filesystem::path& file)
            {
                const auto relative = filesystem::relative(file, source);
                const auto target = destination / relative;
                const auto fileSize = filesystem::file_size(file);
                const auto priority = static_cast<int>(min<uintmax_t>(fileSize, static_cast<uintmax_t>(numeric_limits<int>::max())));
                tasks.push_back({{sequence++, priority}, [file, target, incremental]
                {
                    filesystem::create_directories(target.parent_path());
                    bool copy = !incremental || !filesystem::exists(target);
                    if (!copy) copy = filesystem::file_size(file) != filesystem::file_size(target)
                        || filesystem::last_write_time(file) != filesystem::last_write_time(target);
                    if (copy) filesystem::copy_file(file, target, filesystem::copy_options::overwrite_existing);
                }});
            });
            return Concurrency::ConcurrencyManager::run(std::move(tasks), workers, policy).ok();
        }
        catch (const exception& e) { log("Concurrent backup error: ", e.what()); return false; }
    }
}
