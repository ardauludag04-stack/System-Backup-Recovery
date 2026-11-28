#include "HistoryManager.h"
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace History
{
    void RecordHistory(const Record& record, const std::filesystem::path& path)
    {
        if (!path.parent_path().empty()) std::filesystem::create_directories(path.parent_path());
        std::ofstream out(path, std::ios::app);
        if (!out) throw std::runtime_error("Cannot open history file: " + path.string());
        out << record.operation << '\t' << record.source << '\t' << record.destination << '\t' << record.status << '\n';
        if (!out) throw std::runtime_error("Cannot write history file: " + path.string());
    }

    std::vector<Record> ReadHistory(const std::filesystem::path& path)
    {
        std::vector<Record> records;
        std::ifstream in(path);
        std::string line;
        while (std::getline(in, line))
        {
            Record record;
            const auto a = line.find('\t'), b = a == std::string::npos ? a : line.find('\t', a + 1);
            const auto c = b == std::string::npos ? b : line.find('\t', b + 1);
            if (c == std::string::npos)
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
            record.operation = line.substr(0, a); record.source = line.substr(a + 1, b - a - 1);
            record.destination = line.substr(b + 1, c - b - 1); record.status = line.substr(c + 1);
            records.push_back(std::move(record));
        }
        return records;
    }
}

void AddHistory(const std::string& source, const std::string& destination)
{ History::RecordHistory({"Backup", source, destination, "Success"}); }

void ShowHistory()
{
    for (const auto& record : History::ReadHistory())
        std::cout << record.operation << ": " << record.source << " -> " << record.destination << " [" << record.status << "]\n";
}
