# CMakeList.txt: SystemBackupRecovery için CMake projesi, kaynağı ekleyin ve tanımlayın
# projeye özgü mantık burada bulunur.
#

# Kaynağı bu projenin yürütülebilir dosyasına ekleyin.
cmake_minimum_required(VERSION 3.10)

project(SystemBackupRecovery)

add_executable(SystemBackupRecovery
    ../src/gui/Main.cpp

    ../src/backup/BackupManager.cpp
    ../src/backup/BackupManager.h

    ../src/system/FileManager.cpp
    ../src/system/FileManager.h

    ../src/metadata/HistoryManager.cpp
    ../src/metadata/HistoryManager.h

    ../src/recovery/RecoveryManager.cpp
    ../src/recovery/RecoveryManager.h
)

target_include_directories(SystemBackupRecovery PRIVATE
    ../src/gui
    ../src/backup
    ../src/system
    ../src/metadata
    ../src/recovery
)

set_property(TARGET SystemBackupRecovery PROPERTY CXX_STANDARD 20)
# TODO: Gerekirse testleri ve yükleme hedeflerini ekleyin.
