#include "Logger.h"

#include <chrono>
#include <ctime>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <sstream>

namespace Application
{
    Logger::Logger(std::filesystem::path file) : file_(std::move(file)) {}

    void Logger::info(const std::string& message) { write("INFO", message); }
    void Logger::error(const std::string& message) { write("ERROR", message); }

    void Logger::write(const char* level, const std::string& message)
    {
        std::lock_guard lock(mutex_);
        const auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
        std::tm local{};
        localtime_s(&local, &now);
        std::ostringstream timestamp;
        timestamp << std::put_time(&local, "%Y-%m-%d %H:%M:%S");
        const std::string line = timestamp.str() + " [" + level + "] " + message + "\n";
        std::cout << line;
        try
        {
            if (!file_.parent_path().empty()) std::filesystem::create_directories(file_.parent_path());
            std::ofstream output(file_, std::ios::app);
            if (output) output << line;
        }
        catch (...) { /* Logging must not terminate the application. */ }
    }
}
