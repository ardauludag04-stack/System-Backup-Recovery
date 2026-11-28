#include "HistoryManager.h"
#include <fstream>
#include <chrono>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <mutex>
#include <sstream>
#include <stdexcept>

namespace History
{
    namespace
    {
        std::mutex& historyMutex()
        {
            static std::mutex mutex;
            return mutex;
        }

        std::string escapeField(const std::string& value)
        {
            std::string escaped;
            escaped.reserve(value.size());
            for (const char ch : value)
            {
                if (ch == '\\') escaped += "\\\\";
                else if (ch == '\t') escaped += "\\t";
                else if (ch == '\r') escaped += "\\r";
                else if (ch == '\n') escaped += "\\n";
                else escaped += ch;
            }
            return escaped;
        }

        std::vector<std::string> splitFields(const std::string& line)
        {
            std::vector<std::string> fields(1);
            bool escaped = false;
            for (const char ch : line)
            {
                if (escaped)
                {
                    switch (ch)
                    {
                    case '\\': fields.back() += '\\'; break;
                    case 't': fields.back() += '\t'; break;
                    case 'r': fields.back() += '\r'; break;
                    case 'n': fields.back() += '\n'; break;
                    default: fields.back() += '\\'; fields.back() += ch; break;
                    }
                    escaped = false;
                }
                else if (ch == '\\') escaped = true;
                else if (ch == '\t') fields.emplace_back();
                else fields.back() += ch;
            }
            if (escaped) fields.back() += '\\';
            return fields;
        }

        std::string currentTimestamp()
        {
            const auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
            std::tm local{};
            localtime_s(&local, &now);
            std::ostringstream output;
            output << std::put_time(&local, "%Y-%m-%d %H:%M:%S");
            return output.str();
        }
    }

    void RecordHistory(const Record& record, const std::filesystem::path& path)
    {
        std::lock_guard lock(historyMutex());
        if (!path.parent_path().empty()) std::filesystem::create_directories(path.parent_path());
        std::ofstream out(path, std::ios::app);
        if (!out) throw std::runtime_error("Cannot open history file: " + path.string());
        const auto timestamp = record.timestamp.empty() ? currentTimestamp() : record.timestamp;
        out << "v3\t" << escapeField(timestamp) << '\t' << escapeField(record.operation)
            << '\t' << escapeField(record.source)
            << '\t' << escapeField(record.destination) << '\t'
            << escapeField(record.status) << '\n';
        if (!out) throw std::runtime_error("Cannot write history file: " + path.string());
    }

    std::vector<Record> ReadHistory(const std::filesystem::path& path)
    {
        std::lock_guard lock(historyMutex());
        std::vector<Record> records;
        std::ifstream in(path);
        if (!in)
        {
            std::error_code error;
            const bool exists = std::filesystem::exists(path, error);
            if (error || exists)
                throw std::runtime_error("Cannot read history file: " + path.string());
            return records;
        }
        std::string line;
        while (std::getline(in, line))
        {
            Record record;
            const bool version3 = line.rfind("v3\t", 0) == 0;
            const bool version2 = line.rfind("v2\t", 0) == 0;
            if (version3 || version2) line.erase(0, 3);
            std::vector<std::string> fields;
            if (version3 || version2) fields = splitFields(line);
            else
            {
                std::size_t start = 0;
                while (true)
                {
                    const auto separator = line.find('\t', start);
                    fields.push_back(line.substr(start, separator == std::string::npos ? separator : separator - start));
                    if (separator == std::string::npos) break;
                    start = separator + 1;
                }
            }
            const auto expectedFields = version3 ? 5u : 4u;
            if (fields.size() != expectedFields)
            {
                const auto separator = line.find(" -> ");
                if (separator == std::string::npos) continue;
                record.operation = "Backup";
                record.source = line.substr(0, separator);
                record.destination = line.substr(separator + 4);
                record.status = "Unknown";
                records.push_back(std::move(record));
                continue;
            }
            if (version3)
            {
                record.timestamp = fields[0]; record.operation = fields[1];
                record.source = fields[2]; record.destination = fields[3]; record.status = fields[4];
            }
            else
            {
                record.operation = fields[0]; record.source = fields[1];
                record.destination = fields[2]; record.status = fields[3];
            }
            records.push_back(std::move(record));
        }
        if (!in.eof()) throw std::runtime_error("Error while reading history file: " + path.string());
        return records;
    }
}

void AddHistory(const std::string& source, const std::string& destination)
{ History::RecordHistory({"Backup", source, destination, "Success"}); }

void ShowHistory()
{
    for (const auto& record : History::ReadHistory())
        std::cout << record.timestamp << " " << record.operation << ": " << record.source
            << " -> " << record.destination << " [" << record.status << "]\n";
}
