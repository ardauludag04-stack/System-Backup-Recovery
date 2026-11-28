#include "Config.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>

namespace Application
{
    namespace
    {
        std::string trim(std::string value)
        {
            const auto first = value.find_first_not_of(" \t\r\n");
            if (first == std::string::npos) return {};
            const auto last = value.find_last_not_of(" \t\r\n");
            return value.substr(first, last - first + 1);
        }

        std::filesystem::path resolve(const std::filesystem::path& value,
            const std::filesystem::path& base)
        {
            return value.is_absolute() ? value : (base / value).lexically_normal();
        }

        std::filesystem::path pathFromUtf8(const std::string& value)
        {
            try
            {
                std::u8string encoded;
                encoded.reserve(value.size());
                for (const unsigned char byte : value) encoded.push_back(static_cast<char8_t>(byte));
                return std::filesystem::path(encoded);
            }
            catch (const std::range_error&) { return std::filesystem::path(value); }
        }

        std::string pathToUtf8(const std::filesystem::path& value)
        {
            const auto encoded = value.u8string();
            if (encoded.empty()) return {};
            return {reinterpret_cast<const char*>(encoded.data()), encoded.size()};
        }

        std::filesystem::path environmentPath(const wchar_t* name)
        {
            wchar_t* value = nullptr;
            std::size_t length = 0;
            const auto status = _wdupenv_s(&value, &length, name);
            std::unique_ptr<wchar_t, decltype(&std::free)> owned(value, &std::free);
            if (status != 0 || !value || !*value) return {};
            return std::filesystem::path(value);
        }
    }

    std::filesystem::path Config::defaultConfigPath()
    {
        const auto appData = environmentPath(L"APPDATA");
        if (!appData.empty()) return appData / L"SystemBackupRecovery" / L"app.conf";
        const auto local = environmentPath(L"LOCALAPPDATA");
        if (!local.empty()) return local / L"SystemBackupRecovery" / L"app.conf";
        return std::filesystem::current_path() / "config" / "app.conf";
    }

    Config Config::load(const std::filesystem::path& file)
    {
        Config config;
        config.configFile = file;
        const auto base = file.has_parent_path() ? file.parent_path() : std::filesystem::current_path();
        config.historyFile = base / "backup_history.tsv";
        config.logFile = base / "logs" / "application.log";
        config.workerCount = std::max(1u, std::thread::hardware_concurrency());

        std::ifstream input(file);
        std::string line;
        while (std::getline(input, line))
        {
            line = trim(std::move(line));
            if (line.empty() || line.front() == '#') continue;
            const auto separator = line.find('=');
            if (separator == std::string::npos) continue;
            const auto key = trim(line.substr(0, separator));
            const auto value = trim(line.substr(separator + 1));
            if (key == "source") config.defaultSource = pathFromUtf8(value);
            else if (key == "backup") config.defaultBackup = pathFromUtf8(value);
            else if (key == "history" && !value.empty()) config.historyFile = resolve(pathFromUtf8(value), base);
            else if (key == "log" && !value.empty()) config.logFile = resolve(pathFromUtf8(value), base);
            else if (key == "policy")
            {
                std::string normalized = value;
                std::transform(normalized.begin(), normalized.end(), normalized.begin(),
                    [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
                if (normalized == "fcfs" || normalized == "priority") config.schedulingPolicy = normalized;
            }
            else if (key == "workers" && !value.empty())
            {
                try
                {
                    std::size_t used = 0;
                    const auto parsed = std::stoul(value, &used);
                    if (used == value.size() && parsed > 0 && parsed <= 256)
                        config.workerCount = static_cast<unsigned int>(parsed);
                }
                catch (...) { /* Keep the safe default. */ }
            }
        }
        return config;
    }

    void Config::save() const
    {
        const auto file = configFile.empty() ? defaultConfigPath() : configFile;
        if (!file.parent_path().empty()) std::filesystem::create_directories(file.parent_path());
        std::ofstream output(file, std::ios::trunc);
        if (!output) throw std::runtime_error("Cannot write configuration: " + file.string());
        output << "# System Backup & Recovery settings\n"
            << "source=" << pathToUtf8(defaultSource) << '\n'
            << "backup=" << pathToUtf8(defaultBackup) << '\n'
            << "history=" << pathToUtf8(historyFile) << '\n'
            << "log=" << pathToUtf8(logFile) << '\n'
            << "policy=" << (schedulingPolicy == "fcfs" ? "fcfs" : "priority") << '\n'
            << "workers=" << std::max(1u, std::min(workerCount, 256u)) << '\n';
        if (!output) throw std::runtime_error("Failed writing configuration: " + file.string());
    }
}
