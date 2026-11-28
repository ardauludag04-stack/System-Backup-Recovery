#include "FileManager.h"

#include <windows.h>

#include <atomic>
#include <system_error>

namespace System
{
    bool pathsOverlap(const std::filesystem::path& left,
        const std::filesystem::path& right)
    {
        auto normalize = [](const std::filesystem::path& value)
        {
            std::error_code error;
            auto path = std::filesystem::weakly_canonical(value, error);
            if (error) path = std::filesystem::absolute(value).lexically_normal();
            return path.lexically_normal();
        };
        const auto a = normalize(left), b = normalize(right);
        auto equalComponent = [](const auto& leftComponent, const auto& rightComponent)
        {
#ifdef _WIN32
            const auto leftText = leftComponent.native();
            const auto rightText = rightComponent.native();
            return CompareStringOrdinal(leftText.data(), static_cast<int>(leftText.size()),
                rightText.data(), static_cast<int>(rightText.size()), TRUE) == CSTR_EQUAL;
#else
            return leftComponent == rightComponent;
#endif
        };
        auto prefix = [&](const auto& parent, const auto& child)
        {
            auto p = parent.begin(); auto c = child.begin();
            for (; p != parent.end() && c != child.end() && equalComponent(*p, *c); ++p, ++c) {}
            return p == parent.end();
        };
        return prefix(a, b) || prefix(b, a);
    }

    void copyFileAtomically(const std::filesystem::path& source,
        const std::filesystem::path& destination)
    {
        static std::atomic_uint64_t sequence{0};
        const auto temporary = destination.parent_path() /
            (destination.filename().wstring() + L".sbr-tmp-" +
                std::to_wstring(GetCurrentProcessId()) + L"-" +
                std::to_wstring(sequence.fetch_add(1, std::memory_order_relaxed)));
        try
        {
            std::filesystem::copy_file(source, temporary);
            std::filesystem::last_write_time(temporary, std::filesystem::last_write_time(source));
            if (!MoveFileExW(temporary.c_str(), destination.c_str(),
                MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
                throw std::system_error(static_cast<int>(GetLastError()), std::system_category(),
                    "Cannot atomically replace destination file: " + destination.string());
        }
        catch (...)
        {
            std::error_code ignored;
            std::filesystem::remove(temporary, ignored);
            throw;
        }
    }
}

bool CopyFileContents(std::string source, std::string destination)
{
    try
    {
        const std::filesystem::path from(source), to(destination);
        if (!std::filesystem::is_regular_file(from)) return false;
        if (!to.parent_path().empty()) std::filesystem::create_directories(to.parent_path());
        System::copyFileAtomically(from, to);
        return true;
    }
    catch (const std::filesystem::filesystem_error&) { return false; }
    catch (const std::system_error&) { return false; }
}
