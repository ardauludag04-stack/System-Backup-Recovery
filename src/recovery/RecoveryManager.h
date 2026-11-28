#pragma once
#include <filesystem>
namespace Recovery { bool restoreBackup(const std::filesystem::path& backup, const std::filesystem::path& destination); }
void RestoreBackup();
