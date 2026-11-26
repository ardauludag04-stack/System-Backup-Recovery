#pragma once

#include <filesystem>

namespace Application
{
    struct Config
    {
        std::filesystem::path defaultSource;
        std::filesystem::path defaultBackup;
        std::filesystem::path historyFile = "config/backup_history.txt";
        std::filesystem::path logFile = "logs/application.log";
        unsigned int workerCount = 0;

        static Config load(const std::filesystem::path& file = "config/app.conf");
    };
}
