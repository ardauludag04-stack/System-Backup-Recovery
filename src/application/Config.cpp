#include "Config.h"

#include <fstream>
#include <algorithm>
#include <string>
#include <thread>

namespace Application
{
    Config Config::load(const std::filesystem::path& file)
    {
        Config config;
        config.workerCount = std::max(1u, std::thread::hardware_concurrency());
        std::ifstream input(file);
        std::string line;
        while (std::getline(input, line))
        {
            const auto separator = line.find('=');
            if (separator == std::string::npos) continue;
            const auto key = line.substr(0, separator);
            const auto value = line.substr(separator + 1);
            if (key == "source") config.defaultSource = value;
            else if (key == "backup") config.defaultBackup = value;
            else if (key == "history") config.historyFile = value;
            else if (key == "log") config.logFile = value;
            else if (key == "workers")
            {
                try { config.workerCount = std::max(1u, static_cast<unsigned int>(std::stoul(value))); }
                catch (...) { /* Keep the safe default. */ }
            }
        }
        return config;
    }
}
