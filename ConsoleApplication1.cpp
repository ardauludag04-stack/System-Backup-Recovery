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

namespace
{
    std::string pathToUtf8(const std::filesystem::path& path)
    {
        const auto encoded = path.u8string();
        if (encoded.empty()) return {};
        return {reinterpret_cast<const char*>(encoded.data()), encoded.size()};
    }
}

int wmain(int argc, wchar_t** argv)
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
        const std::wstring wideCommand = argv[1];
        std::string command;
        command.reserve(wideCommand.size());
        for (const wchar_t character : wideCommand)
        {
            if (character > 0x7f) { command = "?"; break; }
            command.push_back(static_cast<char>(character));
        }
        const std::filesystem::path source = argc > 2 ? std::filesystem::path(argv[2]) : config.defaultSource;
        const std::filesystem::path destination = argc > 3 ? std::filesystem::path(argv[3]) : config.defaultBackup;
        bool success = false;
        if (wideCommand == L"history")
        {
            const auto records = History::ReadHistory(config.historyFile);
            for (const auto& record : records)
                std::cout << record.timestamp << " " << record.operation << ": " << record.source
                    << " -> " << record.destination << " [" << record.status << "]\n";
            return 0;
        }
        if (wideCommand == L"full" || wideCommand == L"incremental" || wideCommand == L"full-priority" || wideCommand == L"incremental-priority")
        {
            const bool incremental = wideCommand == L"incremental" || wideCommand == L"incremental-priority";
            const auto policy = wideCommand.ends_with(L"-priority") ? Scheduling::Policy::Priority : Scheduling::Policy::FCFS;
            success = Backup::BackupManager::createBackupConcurrent(source, destination, incremental, config.workerCount, policy);
        }
        else if (wideCommand == L"restore") success = Recovery::restoreBackup(source, destination);
        else if (wideCommand == L"verify")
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
        else if (wideCommand == L"scan")
        {
            Backup::FileScanner::scan(source, [](const auto& file) { std::cout << file.string() << '\n'; });
            return 0;
        }
        else { std::cerr << "Unknown command: " << command << '\n'; return 2; }
        bool historyRecorded = true;
        try
        {
            History::RecordHistory({command, pathToUtf8(source), pathToUtf8(destination), success ? "Success" : "Failed"}, config.historyFile);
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
