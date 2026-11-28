#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace Integrity
{
    enum class FileStatus { Match, Missing, Modified, Unreadable, Extra };
    struct FileResult { std::filesystem::path relativePath; FileStatus status; std::string sourceHash; std::string backupHash; };
    struct Report { std::vector<FileResult> files; bool ok() const; };
    class IntegrityManager
    {
    public:
        static std::string sha256(const std::filesystem::path& file);
        static Report verify(const std::filesystem::path& source, const std::filesystem::path& backup);
    };
}
