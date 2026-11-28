cmake_minimum_required(VERSION 3.21)
project(SystemBackupRecovery LANGUAGES CXX)

set(SBR_CORE_SOURCES
    BackupManager.cpp
    FileScanner.cpp
    src/application/Config.cpp
    src/application/Logger.cpp
    src/concurrency/ConcurrencyManager.cpp
    src/integrity/IntegrityManager.cpp
    src/metadata/HistoryManager.cpp
    src/recovery/RecoveryManager.cpp
    src/scheduling/SchedulingManager.cpp
    src/system/FileManager.cpp
)

add_library(SystemBackupRecoveryCore STATIC ${SBR_CORE_SOURCES})
target_include_directories(SystemBackupRecoveryCore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(SystemBackupRecoveryCore PUBLIC cxx_std_20)
if(WIN32)
    target_link_libraries(SystemBackupRecoveryCore PUBLIC bcrypt)
else()
    message(FATAL_ERROR "SystemBackupRecovery requires Windows CNG (bcrypt)")
endif()

add_executable(SystemBackupRecovery ConsoleApplication1.cpp)
target_link_libraries(SystemBackupRecovery PRIVATE SystemBackupRecoveryCore)

if(WIN32)
    add_executable(SystemBackupRecoveryGUI WIN32 src/gui/Main.cpp)
    target_link_libraries(SystemBackupRecoveryGUI PRIVATE
        SystemBackupRecoveryCore comctl32 shell32 ole32)
endif()

if(MSVC)
    foreach(target IN ITEMS SystemBackupRecoveryCore SystemBackupRecovery)
        target_compile_options(${target} PRIVATE /EHsc)
    endforeach()
    if(TARGET SystemBackupRecoveryGUI)
        target_compile_options(SystemBackupRecoveryGUI PRIVATE /EHsc)
    endif()
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(SystemBackupRecoveryTests tests/TestSuite.cpp tests/TestMain.cpp)
    target_link_libraries(SystemBackupRecoveryTests PRIVATE SystemBackupRecoveryCore)
    if(MSVC)
        target_compile_options(SystemBackupRecoveryTests PRIVATE /EHsc)
    endif()
    foreach(test_name IN ITEMS backup incremental restore restore_overwrite integrity_case access_denied history sha256 queue producer_consumer fcfs priority file_scanner configuration_logging error_handling edge_cases history_persistence config_runtime concurrent_stress)
        add_test(NAME ${test_name} COMMAND SystemBackupRecoveryTests ${test_name})
    endforeach()
    set_tests_properties(backup incremental restore restore_overwrite integrity_case access_denied history sha256 queue producer_consumer fcfs priority file_scanner configuration_logging error_handling edge_cases history_persistence config_runtime concurrent_stress
        PROPERTIES WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
endif()

set_target_properties(SystemBackupRecovery SystemBackupRecoveryCore PROPERTIES CXX_EXTENSIONS OFF)
if(TARGET SystemBackupRecoveryGUI)
    set_target_properties(SystemBackupRecoveryGUI PROPERTIES CXX_EXTENSIONS OFF)
endif()
