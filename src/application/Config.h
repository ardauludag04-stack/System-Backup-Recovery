#pragma once

#include <filesystem>
#include <string>
#include <string>

namespace Application
{
    struct Config
    {
        std::filesystem::path defaultSource;
        std::filesystem::path defaultBackup;
        std::filesystem::path historyFile = "config/backup_history.txt";
        std::filesystem::path logFile = "logs/application.log";
        std::filesystem::path configFile;
        std::string schedulingPolicy = "priority";
        unsigned int workerCount = 0;

        static std::filesystem::path defaultConfigPath();
        static Config load(const std::filesystem::path& file = defaultConfigPath());
        void save() const;
    };
}
