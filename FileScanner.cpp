#include "FileScanner.h"
#include <iostream>




#include <stdexcept>

using namespace std;

namespace Backup
{
    void FileScanner::scan(
        const filesystem::path& source,
        const function<void(const filesystem::path&)>& callback)
    {
        if (!filesystem::exists(source))
        {
            throw filesystem::filesystem_error(
                "Source folder does not exist",
                source,
                make_error_code(errc::no_such_file_or_directory)
            );
        }

        if (!filesystem::is_directory(source))
        {
            throw filesystem::filesystem_error(
                "Source path is not a directory",
                source,
                make_error_code(errc::not_a_directory)
            );
        }

        for (const auto& entry :
            filesystem::recursive_directory_iterator(source))
        {
            // Do not follow file symlinks outside the selected source tree.
            if (entry.is_symlink()) continue;
            if (entry.is_regular_file())
            {
                callback(entry.path());
            }
        }
    }

    void FileScanner::scanDirectories(
        const filesystem::path& source,
        const function<void(const filesystem::path&)>& callback)
    {
        if (!filesystem::exists(source) || !filesystem::is_directory(source))
            throw filesystem::filesystem_error("Source folder does not exist or is not a directory",
                source, make_error_code(errc::not_a_directory));
        callback(source);
        for (const auto& entry : filesystem::recursive_directory_iterator(source))
        {
            if (entry.is_symlink()) continue;
            if (entry.is_directory()) callback(entry.path());
        }
    }
}
