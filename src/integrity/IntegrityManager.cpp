#include "IntegrityManager.h"

#include <windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <fstream>
#include <iomanip>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace Integrity
{
    namespace
    {
        struct AlgorithmHandle { BCRYPT_ALG_HANDLE value{}; ~AlgorithmHandle() { if (value) BCryptCloseAlgorithmProvider(value, 0); } };
        struct HashHandle { BCRYPT_HASH_HANDLE value{}; ~HashHandle() { if (value) BCryptDestroyHash(value); } };
        void check(NTSTATUS status, const char* action) { if (status < 0) throw std::runtime_error(action); }

        bool sameRelativePath(const std::filesystem::path& left,
            const std::filesystem::path& right)
        {
            const auto leftText = left.lexically_normal().native();
            const auto rightText = right.lexically_normal().native();
            return CompareStringOrdinal(leftText.data(), static_cast<int>(leftText.size()),
                rightText.data(), static_cast<int>(rightText.size()), TRUE) == CSTR_EQUAL;
        }
    }

    bool Report::ok() const
    {
        for (const auto& file : files) if (file.status != FileStatus::Match) return false;
        return true;
    }

    std::string IntegrityManager::sha256(const std::filesystem::path& file)
    {
        std::ifstream input(file, std::ios::binary);
        if (!input) throw std::runtime_error("Cannot open file for SHA-256: " + file.string());
        AlgorithmHandle algorithm;
        check(BCryptOpenAlgorithmProvider(&algorithm.value, BCRYPT_SHA256_ALGORITHM, nullptr, 0), "BCryptOpenAlgorithmProvider failed");
        DWORD objectLength = 0, hashLength = 0, returned = 0;
        check(BCryptGetProperty(algorithm.value, BCRYPT_OBJECT_LENGTH, reinterpret_cast<PUCHAR>(&objectLength), sizeof(objectLength), &returned, 0), "Cannot read SHA-256 object size");
        check(BCryptGetProperty(algorithm.value, BCRYPT_HASH_LENGTH, reinterpret_cast<PUCHAR>(&hashLength), sizeof(hashLength), &returned, 0), "Cannot read SHA-256 digest size");
        std::vector<UCHAR> object(objectLength), digest(hashLength), buffer(64 * 1024);
        HashHandle hash;
        check(BCryptCreateHash(algorithm.value, &hash.value, object.data(), objectLength, nullptr, 0, 0), "BCryptCreateHash failed");
        while (input)
        {
            input.read(reinterpret_cast<char*>(buffer.data()), static_cast<std::streamsize>(buffer.size()));
            const auto count = static_cast<ULONG>(input.gcount());
            if (count) check(BCryptHashData(hash.value, buffer.data(), count, 0), "BCryptHashData failed");
        }
        if (!input.eof()) throw std::runtime_error("Error reading file for SHA-256: " + file.string());
        check(BCryptFinishHash(hash.value, digest.data(), hashLength, 0), "BCryptFinishHash failed");
        std::ostringstream output;
        output << std::hex << std::setfill('0');
        for (UCHAR byte : digest) output << std::setw(2) << static_cast<unsigned int>(byte);
        return output.str();
    }

    Report IntegrityManager::verify(const std::filesystem::path& source, const std::filesystem::path& backup)
    {
        if (!std::filesystem::is_directory(source)) throw std::runtime_error("Source folder does not exist or is inaccessible");
        if (!std::filesystem::is_directory(backup)) throw std::runtime_error("Backup folder does not exist or is inaccessible");
        Report report;
        std::vector<std::filesystem::path> sourceFiles;
        for (const auto& entry : std::filesystem::recursive_directory_iterator(source))
        {
            if (entry.is_symlink() || !entry.is_regular_file()) continue;
            FileResult result;
            result.relativePath = std::filesystem::relative(entry.path(), source);
            sourceFiles.push_back(result.relativePath);
            const auto backupFile = backup / result.relativePath;
            try
            {
                result.sourceHash = sha256(entry.path());
                if (!std::filesystem::exists(backupFile)) result.status = FileStatus::Missing;
                else
                {
                    result.backupHash = sha256(backupFile);
                    result.status = result.sourceHash == result.backupHash ? FileStatus::Match : FileStatus::Modified;
                }
            }
            catch (...) { result.status = FileStatus::Unreadable; }
            report.files.push_back(std::move(result));
        }
        for (const auto& entry : std::filesystem::recursive_directory_iterator(backup))
        {
            if (entry.is_symlink() || !entry.is_regular_file()) continue;
            const auto relative = std::filesystem::relative(entry.path(), backup);
            if (std::find_if(sourceFiles.begin(), sourceFiles.end(), [&](const auto& sourcePath)
                { return sameRelativePath(sourcePath, relative); }) != sourceFiles.end()) continue;
            FileResult extra;
            extra.relativePath = relative;
            extra.status = FileStatus::Extra;
            try { extra.backupHash = sha256(entry.path()); }
            catch (...) { extra.status = FileStatus::Unreadable; }
            report.files.push_back(std::move(extra));
        }
        return report;
    }
}
