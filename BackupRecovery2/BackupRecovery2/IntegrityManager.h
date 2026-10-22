#pragma once

#include <filesystem>
#include <string>

using namespace std;

namespace Integrity
{
    class IntegrityManager
    {
    public:

        // Dosyanýn hash deðerini hesaplar
        static string calculateHash(
            const filesystem::path& file
        );


        // Ýki klasördeki tüm dosyalarýn bütünlüðünü kontrol eder
        static bool verifyBackupIntegrity(
            const filesystem::path& source,
            const filesystem::path& backup
        );

    };
}
