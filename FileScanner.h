#pragma once
#include <filesystem>
#include <functional>
#include <iostream>



using namespace std;

namespace Backup
{
    class FileScanner
    {
    public:
        static void scan(
            const filesystem::path& source,
            const function<void(const filesystem::path&)>& callback
        );
        static void scanDirectories(
            const filesystem::path& source,
            const function<void(const filesystem::path&)>& callback
        );
    };
}


