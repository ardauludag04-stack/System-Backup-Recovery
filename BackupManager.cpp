#include "BackupManager.h"

#include "FileScanner.h"
#include "src/concurrency/ConcurrencyManager.h"
#include "src/integrity/IntegrityManager.h"
#include "src/system/FileManager.h"

#include <algorithm>
#include <atomic>
#include <limits>
#include <stdexcept>
#include <thread>
#include <vector>

namespace Backup
{
    namespace
    {
        bool runBackup(const std::filesystem::path& source,
            const std::filesystem::path& destination, bool incremental,
            std::size_t workers, Scheduling::Policy policy, ProgressCallback progress,
            std::string* error)
        {
            if (!std::filesystem::is_directory(source)) return false;
            if (System::pathsOverlap(source, destination)) return false;

            std::filesystem::create_directories(destination);
            std::vector<std::filesystem::path> directories;
            FileScanner::scanDirectories(source, [&](const auto& path)
            {
                const auto target = destination / std::filesystem::relative(path, source);
                std::filesystem::create_directories(target);
                directories.push_back(path);
            });
            std::vector<std::filesystem::path> files;
            FileScanner::scan(source, [&](const auto& path) { files.push_back(path); });

            std::atomic_size_t completed{0};
            std::vector<Concurrency::Task> tasks;
            tasks.reserve(files.size());
            std::uint64_t sequence = 0;
            for (const auto& file : files)
            {
                const auto relative = std::filesystem::relative(file, source);
                const auto target = destination / relative;
                const auto size = std::filesystem::file_size(file);
                const auto priority = static_cast<int>(std::min<std::uintmax_t>(
                    size, static_cast<std::uintmax_t>(std::numeric_limits<int>::max())));
                tasks.push_back({{sequence++, priority}, [=, &completed, &progress]
                {
                    struct Notify
                    {
                        std::atomic_size_t& completed;
                        const ProgressCallback& callback;
                        std::size_t total;
                        ~Notify()
                        {
                            const auto count = ++completed;
                            if (callback) { try { callback(count, total); } catch (...) {} }
                        }
                    } notify{completed, progress, files.size()};

                    std::filesystem::create_directories(target.parent_path());
                    bool copy = !incremental || !std::filesystem::is_regular_file(target);
                    if (!copy)
                    {
                        // Timestamp and size are only hints; a hash comparison prevents
                        // missing same-size edits made within filesystem timestamp granularity.
                        copy = Integrity::IntegrityManager::sha256(file) !=
                            Integrity::IntegrityManager::sha256(target) ||
                            std::filesystem::last_write_time(file) !=
                            std::filesystem::last_write_time(target);
                    }
                    if (copy)
                    {
                        System::copyFileAtomically(file, target);
                    }
                }});
            }

            const auto result = Concurrency::ConcurrencyManager::run(
                std::move(tasks), workers, policy);
            if (result.ok())
            {
                for (const auto& directory : directories)
                {
                    const auto target = destination / std::filesystem::relative(directory, source);
                    std::filesystem::last_write_time(target, std::filesystem::last_write_time(directory));
                }
            }
            if (!result.ok() && error && !result.errors.empty()) *error = result.errors.front();
            return result.ok();
        }
    }

    bool BackupManager::createFullBackup(const std::filesystem::path& source,
        const std::filesystem::path& destination)
    {
        return createBackupConcurrent(source, destination, false,
            std::max(1u, std::thread::hardware_concurrency()), Scheduling::Policy::FCFS);
    }

    bool BackupManager::createIncrementalBackup(const std::filesystem::path& source,
        const std::filesystem::path& destination)
    {
        return createBackupConcurrent(source, destination, true,
            std::max(1u, std::thread::hardware_concurrency()), Scheduling::Policy::FCFS);
    }

    bool BackupManager::createConcurrentBackups(const std::filesystem::path& source,
        const std::filesystem::path& fullDestination,
        const std::filesystem::path& incrementalDestination)
    {
        if (System::pathsOverlap(fullDestination, incrementalDestination)) return false;
        std::atomic_bool fullResult{false}, incrementalResult{false};
        std::jthread full([&] { fullResult = createFullBackup(source, fullDestination); });
        std::jthread incremental([&] { incrementalResult = createIncrementalBackup(source, incrementalDestination); });
        full.join();
        incremental.join();
        return fullResult && incrementalResult;
    }

    bool BackupManager::createBackupConcurrent(const std::filesystem::path& source,
        const std::filesystem::path& destination, bool incremental,
        std::size_t workers, Scheduling::Policy policy, ProgressCallback progress,
        std::string* error)
    {
        try
        {
            const auto result = runBackup(source, destination, incremental, workers, policy, std::move(progress), error);
            if (!result && error && error->empty()) *error = "Source is invalid or backup paths overlap.";
            return result;
        }
        catch (const std::exception& exception)
        {
            if (error) *error = exception.what();
            return false;
        }
        catch (...)
        {
            if (error) *error = "Unknown backup failure.";
            return false;
        }
    }
}
