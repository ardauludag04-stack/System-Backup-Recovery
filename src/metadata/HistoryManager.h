#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace History
{
    struct Record { std::string operation, source, destination, status, timestamp; };
    void RecordHistory(const Record& record, const std::filesystem::path& file = "config/backup_history.txt");
    std::vector<Record> ReadHistory(const std::filesystem::path& file = "config/backup_history.txt");
}

void AddHistory(const std::string& source, const std::string& destination);
void ShowHistory();
