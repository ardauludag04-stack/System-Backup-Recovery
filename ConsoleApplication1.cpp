#include "BackupManager.h"
#include "FileScanner.h"
#include "src/application/Config.h"
#include "src/application/Logger.h"
#include "src/integrity/IntegrityManager.h"
#include "src/metadata/HistoryManager.h"
#include "src/recovery/RecoveryManager.h"
#include "src/scheduling/SchedulingManager.h"

#include <iostream>
#include <string>

int main(int argc, char** argv)
{
    const auto config = Application::Config::load();
    Application::Logger logger(config.logFile);
    if (argc < 2)
    {
        std::cerr << "Usage: SystemBackupRecovery <full|incremental|full-priority|incremental-priority|restore|verify|scan|history> [source] [destination]\n";
        std::cerr << "Settings: " << config.configFile.string() << '\n';
        return 2;
    }
    try
    {
        const std::string command = argv[1];
        const std::filesystem::path source = argc > 2 ? argv[2] : config.defaultSource;
        const std::filesystem::path destination = argc > 3 ? argv[3] : config.defaultBackup;
        bool success = false;
        if (command == "history")
        {
            const auto records = History::ReadHistory(config.historyFile);
            for (const auto& record : records)
                std::cout << record.timestamp << " " << record.operation << ": " << record.source
                    << " -> " << record.destination << " [" << record.status << "]\n";
            return 0;
        }
        if (command == "full" || command == "incremental" || command == "full-priority" || command == "incremental-priority")
        {
            const bool incremental = command == "incremental" || command == "incremental-priority";
            const auto policy = command.ends_with("-priority") ? Scheduling::Policy::Priority : Scheduling::Policy::FCFS;
            success = Backup::BackupManager::createBackupConcurrent(source, destination, incremental, config.workerCount, policy);
        }
        else if (command == "restore") success = Recovery::restoreBackup(source, destination);
        else if (command == "verify")
        {
            const auto report = Integrity::IntegrityManager::verify(source, destination);
            for (const auto& file : report.files)
            {
                const char* label = "unreadable";
                switch (file.status)
                {
                case Integrity::FileStatus::Match: label = "match"; break;
                case Integrity::FileStatus::Missing: label = "missing"; break;
                case Integrity::FileStatus::Modified: label = "modified"; break;
                case Integrity::FileStatus::Unreadable: label = "unreadable"; break;
                case Integrity::FileStatus::Extra: label = "extra"; break;
                }
                std::cout << file.relativePath.string() << ": " << label << '\n';
            }
            success = report.ok();
        }
        else if (command == "scan")
        {
            Backup::FileScanner::scan(source, [](const auto& file) { std::cout << file.string() << '\n'; });
            return 0;
        }
        else { std::cerr << "Unknown command: " << command << '\n'; return 2; }
        bool historyRecorded = true;
        try
        {
            History::RecordHistory({command, source.string(), destination.string(), success ? "Success" : "Failed"}, config.historyFile);
        }
        catch (const std::exception& error)
        {
            historyRecorded = false;
            logger.error(std::string("History write failed: ") + error.what());
        }
        if (success) logger.info(command + " completed successfully");
        else logger.error(command + " failed");
        return success && historyRecorded ? 0 : 1;
    }
    catch (const std::exception& error)
    {
        logger.error(error.what());
        return 1;
    }
}
