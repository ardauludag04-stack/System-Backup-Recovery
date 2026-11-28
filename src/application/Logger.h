#pragma once

#include <filesystem>
#include <mutex>
#include <string>

namespace Application
{
    class Logger
    {
    public:
        explicit Logger(std::filesystem::path file);
        void info(const std::string& message);
        void error(const std::string& message);
    private:
        void write(const char* level, const std::string& message);
        std::filesystem::path file_;
        std::mutex mutex_;
    };
}
