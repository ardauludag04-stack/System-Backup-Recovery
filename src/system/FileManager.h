#pragma once
#include <filesystem>
#include <string>

namespace System
{
    bool pathsOverlap(const std::filesystem::path& left,
        const std::filesystem::path& right);
    void copyFileAtomically(const std::filesystem::path& source,
        const std::filesystem::path& destination);
}

bool CopyFileContents(std::string source, std::string destination);
