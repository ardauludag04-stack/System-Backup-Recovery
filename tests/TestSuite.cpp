#include "TestSuite.h"

#define NOMINMAX
#include <windows.h>

#include "../BackupManager.h"
#include "../FileScanner.h"
#include "../src/concurrency/ConcurrencyManager.h"
#include "../src/concurrency/ThreadSafeQueue.h"
#include "../src/application/Config.h"
#include "../src/application/Logger.h"
#include "../src/integrity/IntegrityManager.h"
#include "../src/metadata/HistoryManager.h"
#include "../src/recovery/RecoveryManager.h"
#include "../src/scheduling/SchedulingManager.h"
#include "../src/system/FileManager.h"

#include <atomic>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <chrono>
#include <thread>
#include <vector>

namespace Tests
{
    namespace
    {
        void require(bool condition, const char* message) { if (!condition) throw std::runtime_error(message); }
        std::filesystem::path uniqueTemp(const char* name)
        {
            return std::filesystem::temp_directory_path() /
                (std::string("sbr_") + name + "_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        }
        void testSha256()
        {
            const auto file = uniqueTemp("sha256");
            { std::ofstream output(file, std::ios::binary | std::ios::trunc); }
            require(Integrity::IntegrityManager::sha256(file) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855", "SHA-256 empty-file test failed");
            std::filesystem::remove(file);
        }
        void testFileScanner()
        {
            const auto root = uniqueTemp("scanner"); std::filesystem::create_directories(root / "nested");
            { std::ofstream f(root / "nested" / "a"); f << "scan"; }
            std::size_t count = 0;
            Backup::FileScanner::scan(root, [&](const auto&) { ++count; });
            require(count == 1, "File scanner did not find the nested file");
            std::filesystem::remove_all(root);
        }
        void testConfigurationAndLogger()
        {
            const auto root = uniqueTemp("application"); std::filesystem::create_directories(root);
            const auto configFile = root / "app.conf";
            { std::ofstream f(configFile); f << "source=source-dir\nbackup=backup-dir\nhistory=history.txt\nlog=app.log\nworkers=2\n"; }
            const auto config = Application::Config::load(configFile);
            require(config.defaultSource == "source-dir" && config.defaultBackup == "backup-dir" && config.workerCount == 2, "Configuration loading failed");
            Application::Logger logger(root / "app.log"); logger.info("test info"); logger.error("test error");
            std::vector<std::thread> logWriters;
            for (int i = 0; i < 4; ++i)
                logWriters.emplace_back([&, i]
                {
                    Application::Logger independentLogger(root / "app.log");
                    for (int line = 0; line < 3; ++line)
                        independentLogger.info("concurrent " + std::to_string(i) + ":" + std::to_string(line));
                });
            for (auto& writer : logWriters) writer.join();
            require(std::filesystem::file_size(root / "app.log") > 0, "Logger did not persist messages");
            { std::ifstream log(root / "app.log"); std::size_t lines = 0; std::string line;
                while (std::getline(log, line)) ++lines;
                require(lines == 14, "Concurrent logger instances lost or interleaved log records"); }
            std::filesystem::remove_all(root);
        }
        void testQueue()
        {
            Concurrency::ThreadSafeQueue<int> queue;
            require(queue.push(7), "Queue rejected an open push");
            queue.close(); int item = 0;
            require(queue.waitPop(item) && item == 7 && !queue.waitPop(item) && !queue.push(8), "Queue close/drain behavior failed");
        }
        void testProducerConsumer()
        {
            std::atomic_int value{0};
            std::vector<Concurrency::Task> tasks;
            for (int i = 0; i < 64; ++i) tasks.push_back({{static_cast<std::uint64_t>(i), i % 3}, [&value] { ++value; }});
            const auto run = Concurrency::ConcurrencyManager::run(std::move(tasks), 4, Scheduling::Policy::Priority);
            require(run.ok() && run.completed == 64 && value == 64, "Producer-consumer worker run failed");
        }
        void testScheduling()
        {
            const auto fcfs = Scheduling::order({{2, 0}, {1, 0}}, Scheduling::Policy::FCFS);
            require(fcfs[0].sequence == 1 && fcfs[1].sequence == 2, "FCFS ordering failed");
            const auto priority = Scheduling::order({{1, 1}, {2, 5}, {3, 5}}, Scheduling::Policy::Priority);
            require(priority[0].sequence == 2 && priority[1].sequence == 3 && priority[2].sequence == 1, "Priority ordering failed");
        }
        void testWorkerErrors()
        {
            std::atomic_int value{0};
            std::vector<Concurrency::Task> faultTasks;
            faultTasks.push_back({{0, 0}, [] { throw std::runtime_error("expected worker error"); }});
            faultTasks.push_back({{1, 0}, [&value] { ++value; }});
            const auto faultRun = Concurrency::ConcurrencyManager::run(std::move(faultTasks), 2, Scheduling::Policy::FCFS);
            require(!faultRun.ok() && faultRun.completed == 1 && faultRun.errors.size() == 1,
                "Worker exception was not isolated and reported");
        }
        void testBackupRestoreHistory()
        {
            const auto root = uniqueTemp("integration");
            const auto source = root / "source";
            const auto backup = root / "backup";
            const auto restored = root / "restored";
            const auto history = root / "history.txt";
            std::filesystem::create_directories(source / "nested");
            { std::ofstream output(source / "nested" / "sample.txt", std::ios::binary); output << "first"; }
            require(Backup::BackupManager::createFullBackup(source, backup), "Full backup failed");
            require(Recovery::restoreBackup(backup, restored), "Restore failed");
            require(Integrity::IntegrityManager::verify(source, backup).ok(), "Backup verification failed");
            require(std::filesystem::last_write_time(source / "nested" / "sample.txt") ==
                std::filesystem::last_write_time(backup / "nested" / "sample.txt"), "Backup metadata timestamp was not preserved");
            { std::ofstream output(backup / "nested" / "sample.txt", std::ios::binary | std::ios::trunc); output << "corrupt"; }
            const auto changed = uniqueTemp("changed");
            { std::ofstream output(changed, std::ios::binary); output << "corrupt"; }
            require(Integrity::IntegrityManager::sha256(changed) != Integrity::IntegrityManager::sha256(source / "nested" / "sample.txt"), "SHA-256 failed to detect different content");
            { std::ofstream output(source / "nested" / "sample.txt", std::ios::binary | std::ios::trunc); output << "changed"; }
            require(Backup::BackupManager::createIncrementalBackup(source, backup), "Sequential incremental backup failed");
            require(Integrity::IntegrityManager::verify(source, backup).ok(), "Sequential incremental backup verification failed");
            { std::ofstream output(source / "nested" / "sample.txt", std::ios::binary | std::ios::trunc); output << "changed again"; }
            require(Backup::BackupManager::createBackupConcurrent(source, backup, true, 2, Scheduling::Policy::FCFS), "Concurrent incremental backup failed");
            require(Integrity::IntegrityManager::verify(source, backup).ok(), "Concurrent updated backup failed verification");
            History::RecordHistory({"Test", source.string(), backup.string(), "Success"}, history);
            require(History::ReadHistory(history).size() == 1, "Persistent history roundtrip failed");
            require(!Backup::BackupManager::createFullBackup(root / "invalid-source", root / "invalid-target"),
                "Invalid source path was not handled");
            std::filesystem::remove_all(root);
            std::filesystem::remove(changed);
        }
        void testBackup()
        {
            const auto root = uniqueTemp("backup"); const auto src = root / "src", dst = root / "dst";
            std::filesystem::create_directories(src); { std::ofstream f(src / "a"); f << "backup"; }
            require(Backup::BackupManager::createBackupConcurrent(src, dst, false, 2, Scheduling::Policy::FCFS), "Concurrent full backup failed");
            require(std::filesystem::exists(dst / "a"), "Backup output missing");
            std::filesystem::remove_all(root);
        }
        void testRestore()
        {
            const auto root = uniqueTemp("restore"); const auto backup = root / "backup", dst = root / "restore";
            std::filesystem::create_directories(backup); { std::ofstream f(backup / "a"); f << "restored"; }
            require(Recovery::restoreBackup(backup, dst), "Restore failed");
            { std::ifstream f(dst / "a"); std::string value; f >> value; require(value == "restored", "Restored content differs"); }
            std::filesystem::remove_all(root);
        }
        void testRestoreOverwritesModifiedSource()
        {
            const auto root = uniqueTemp("restore_overwrite");
            const auto source = root / "source";
            const auto backup = root / "backup";
            std::filesystem::create_directories(source);
            std::filesystem::create_directories(backup);
            { std::ofstream out(source / "report.txt", std::ios::binary); out << "RESTORE TEST - Version 3"; }
            { std::ofstream out(backup / "report.txt", std::ios::binary); out << "Version 2"; }

            require(Recovery::restoreBackup(backup, source), "Restore of modified source failed");
            std::ifstream restored(source / "report.txt", std::ios::binary);
            std::string content((std::istreambuf_iterator<char>(restored)), std::istreambuf_iterator<char>());
            restored.close();
            require(content == "Version 2", "Restore did not overwrite Source with the backup content");
            require(Integrity::IntegrityManager::sha256(source / "report.txt") ==
                Integrity::IntegrityManager::sha256(backup / "report.txt"),
                "Restore reported success without matching the backup content");
            std::filesystem::remove_all(root);
        }
        void testIntegrityCaseInsensitivePaths()
        {
            const auto root = uniqueTemp("integrity_case");
            const auto source = root / "source", backup = root / "backup";
            std::filesystem::create_directories(source);
            std::filesystem::create_directories(backup);
            { std::ofstream out(source / "Report.txt", std::ios::binary); out << "same content"; }
            { std::ofstream out(backup / "report.txt", std::ios::binary); out << "same content"; }
            const auto report = Integrity::IntegrityManager::verify(source, backup);
            require(report.ok(), "Integrity check treated a Windows case-only filename difference as extra");
            std::filesystem::remove_all(root);
        }
        void testDeniedSourceFile()
        {
            const auto root = uniqueTemp("access_denied");
            const auto source = root / "source", backup = root / "backup";
            std::filesystem::create_directories(source);
            const auto lockedFile = source / "locked.bin";
            { std::ofstream out(lockedFile, std::ios::binary); out << "cannot be read while exclusively locked"; }

            struct HandleGuard
            {
                HANDLE value = INVALID_HANDLE_VALUE;
                ~HandleGuard() { if (value != INVALID_HANDLE_VALUE) CloseHandle(value); }
            } lock;
            for (int attempt = 0; attempt < 10 && lock.value == INVALID_HANDLE_VALUE; ++attempt)
            {
                lock.value = CreateFileW(lockedFile.c_str(), GENERIC_READ, 0, nullptr,
                    OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
                if (lock.value == INVALID_HANDLE_VALUE) Sleep(20);
            }
            require(lock.value != INVALID_HANDLE_VALUE, "Could not lock source file for access-denied test");

            const bool result = Backup::BackupManager::createFullBackup(source, backup);
            CloseHandle(lock.value);
            lock.value = INVALID_HANDLE_VALUE;
            require(!result, "Backup reported success after source file access was denied");
            require(!std::filesystem::exists(backup / "locked.bin"),
                "Failed copy left a completed destination file behind");
            std::filesystem::remove_all(root);
        }
        void testHistory()
        {
            const auto file = uniqueTemp("history");
            History::RecordHistory({"Backup", "src", "dst", "Success"}, file);
            const auto records = History::ReadHistory(file);
            require(records.size() == 1 && records[0].operation == "Backup" && records[0].status == "Success", "History roundtrip failed");
            std::filesystem::remove(file);
        }
        void testIncrementalBackup()
        {
            const auto root = uniqueTemp("incremental"); const auto src = root / "src", dst = root / "dst";
            std::filesystem::create_directories(src); { std::ofstream f(src / "a"); f << "one"; }
            require(Backup::BackupManager::createFullBackup(src, dst), "Initial full backup failed");
            { std::ofstream f(src / "a", std::ios::trunc); f << "two"; }
            require(Backup::BackupManager::createIncrementalBackup(src, dst), "Incremental backup failed");
            require(Integrity::IntegrityManager::verify(src, dst).ok(), "Incremental backup content mismatch");
            { std::ofstream f(src / "a", std::ios::trunc); f << "three"; }
            require(Backup::BackupManager::createBackupConcurrent(src, dst, true, 2, Scheduling::Policy::Priority), "Concurrent incremental backup failed");
            require(Integrity::IntegrityManager::verify(src, dst).ok(), "Concurrent incremental backup content mismatch");
            std::filesystem::remove_all(root);
        }
        void testEdgeCases()
        {
            const auto root = uniqueTemp("edge_cases");
            const auto source = root / "source", backup = root / "backup", restored = root / "restored";
            std::filesystem::create_directories(source / "nested" / "empty");
            require(Backup::BackupManager::createFullBackup(source, backup), "Empty source folder backup failed");
            require(std::filesystem::is_directory(backup / "nested" / "empty"),
                "Full backup did not preserve an empty nested directory");
            require(Integrity::IntegrityManager::verify(source, backup).ok(), "Empty backup did not verify");

            const auto sample = source / "nested" / "sample.bin";
            { std::ofstream out(sample, std::ios::binary); out << "AAAA"; }
            require(Backup::BackupManager::createFullBackup(source, backup), "Nested full backup failed");
            const auto originalTime = std::filesystem::last_write_time(sample);
            { std::ofstream out(sample, std::ios::binary | std::ios::trunc); out << "BBBB"; }
            std::filesystem::last_write_time(sample, originalTime);
            std::filesystem::last_write_time(backup / "nested" / "sample.bin", originalTime);
            std::atomic_size_t progressCount{0};
            require(Backup::BackupManager::createBackupConcurrent(source, backup, true, 3,
                Scheduling::Policy::FCFS, [&](std::size_t, std::size_t) { ++progressCount; }),
                "Incremental backup missed a same-size edit with matching timestamps");
            require(progressCount == 1, "Backup progress did not report each scanned file");
            require(Integrity::IntegrityManager::verify(source, backup).ok(),
                "Same-size incremental edit was not copied correctly");

            std::vector<char> large(4 * 1024 * 1024);
            for (std::size_t i = 0; i < large.size(); ++i) large[i] = static_cast<char>((i * 31) % 251);
            { std::ofstream out(source / "large.dat", std::ios::binary); out.write(large.data(), static_cast<std::streamsize>(large.size())); }
            require(Backup::BackupManager::createBackupConcurrent(source, backup, false, 4,
                Scheduling::Policy::Priority), "Large-file concurrent backup failed");
            require(std::filesystem::file_size(backup / "large.dat") == large.size(), "Large file was truncated in backup");
            require(Recovery::restoreBackup(backup, restored), "Nested restore failed");
            require(std::filesystem::is_directory(restored / "nested" / "empty"),
                "Restore did not preserve an empty nested directory");
            require(Integrity::IntegrityManager::verify(source, restored).ok(), "Restored tree differs from source");
            const auto pairFull = root / "pair-full", pairIncremental = root / "pair-incremental";
            require(Backup::BackupManager::createConcurrentBackups(source, pairFull, pairIncremental),
                "Parallel full/incremental operations failed");
            require(Integrity::IntegrityManager::verify(source, pairFull).ok() &&
                Integrity::IntegrityManager::verify(source, pairIncremental).ok(),
                "Parallel backup destinations did not both verify");

            std::filesystem::remove(backup / "nested" / "sample.bin");
            { std::ofstream extra(backup / "stale.bin"); extra << "stale"; }
            const auto report = Integrity::IntegrityManager::verify(source, backup);
            bool sawMissing = false, sawExtra = false;
            for (const auto& file : report.files)
            {
                sawMissing |= file.relativePath == std::filesystem::path("nested/sample.bin") && file.status == Integrity::FileStatus::Missing;
                sawExtra |= file.relativePath == std::filesystem::path("stale.bin") && file.status == Integrity::FileStatus::Extra;
            }
            require(sawMissing && sawExtra && !report.ok(),
                (std::string("Integrity verification did not report missing and extra files (missing=") +
                    (sawMissing ? "true" : "false") + ", extra=" + (sawExtra ? "true" : "false") + ")").c_str());
            require(!Recovery::restoreBackup(backup, backup / "inside"), "Restore accepted overlapping backup and destination");
            require(!Backup::BackupManager::createFullBackup(root / "missing", root / "bad-destination"),
                "Backup accepted a missing source");
            require(!Backup::BackupManager::createFullBackup(source, source / "inside"),
                "Backup accepted a destination inside its source tree");
            require(System::pathsOverlap(source, root / "SOURCE" / "inside"),
                "Windows path comparison missed a case-insensitive overlap");
            std::filesystem::remove_all(root);
        }

        void testHistoryPersistence()
        {
            const auto file = uniqueTemp("history_persistence");
            const History::Record input{"backup", "source\twith-tab", "dest\\with-slash\nnext", "Success"};
            History::RecordHistory(input, file);
            const auto firstRead = History::ReadHistory(file);
            const auto afterRestart = History::ReadHistory(file);
            require(firstRead.size() == 1 && afterRestart.size() == 1 && afterRestart[0].timestamp.size() == 19,
                "History did not persist a timestamp across separate reads");
            require(afterRestart[0].source == input.source && afterRestart[0].destination == input.destination,
                "History did not roundtrip escaped path characters");
            require(History::ReadHistory(uniqueTemp("missing_history")).empty(),
                "A missing history file should be treated as empty history");
            bool unreadableHistoryRejected = false;
            try { (void)History::ReadHistory(file.parent_path()); }
            catch (const std::runtime_error&) { unreadableHistoryRejected = true; }
            require(unreadableHistoryRejected, "An unreadable history path was silently treated as empty history");
            std::vector<std::thread> writers;
            for (int thread = 0; thread < 8; ++thread)
                writers.emplace_back([&, thread]
                {
                    for (int record = 0; record < 16; ++record)
                        History::RecordHistory({"concurrent", std::to_string(thread),
                            std::to_string(record), "Success"}, file);
                });
            for (auto& writer : writers) writer.join();
            const auto concurrentRecords = History::ReadHistory(file);
            require(concurrentRecords.size() == 129,
                "Concurrent history writers lost or interleaved records");
            for (std::size_t i = 1; i < concurrentRecords.size(); ++i)
                require(concurrentRecords[i].operation == "concurrent" &&
                    concurrentRecords[i].status == "Success",
                    "A concurrent history record was corrupted");
            const auto legacy = uniqueTemp("history_legacy");
            { std::ofstream out(legacy); out << "Backup\tC:\\old\\source\tD:\\old\\backup\tSuccess\n"; }
            const auto oldRecords = History::ReadHistory(legacy);
            require(oldRecords.size() == 1 && oldRecords[0].source == "C:\\old\\source",
                "Legacy TSV history damaged Windows path separators");
            const auto version2 = uniqueTemp("history_v2");
            { std::ofstream out(version2); out << "v2\tBackup\tC:\\old\\source\tD:\\old\\backup\tSuccess\n"; }
            const auto version2Records = History::ReadHistory(version2);
            require(version2Records.size() == 1 && version2Records[0].source == "C:\\old\\source",
                "Version 2 escaped history was not read compatibly");
            const auto arrowHistory = uniqueTemp("history_arrow_legacy");
            { std::ofstream out(arrowHistory); out << "example.txt -> Backups/example_backup.txt\n"; }
            const auto arrowRecords = History::ReadHistory(arrowHistory);
            require(arrowRecords.size() == 1 && arrowRecords[0].operation == "Backup" &&
                arrowRecords[0].destination == "Backups/example_backup.txt",
                "Original arrow-style history was not read compatibly");
            std::filesystem::remove(file);
            std::filesystem::remove(legacy);
            std::filesystem::remove(version2);
            std::filesystem::remove(arrowHistory);
        }

        void testConfigRuntime()
        {
            const auto root = uniqueTemp("config_runtime");
            std::filesystem::create_directories(root);
            const auto file = root / "app.conf";
            { std::ofstream out(file); out << " # comment\nworkers=7\nworkers=3junk\npolicy=FCFS\nhistory=history.tsv\nlog=logs/app.log\n"; }
            auto config = Application::Config::load(file);
            require(config.workerCount == 7, "Invalid worker setting overwrote the last valid value");
            require(config.historyFile == root / "history.tsv" && config.logFile == root / "logs" / "app.log",
                "Relative runtime paths were not resolved against the configuration folder");
            require(config.schedulingPolicy == "fcfs", "Scheduling policy was not loaded case-insensitively");
            config.workerCount = 2;
            config.defaultSource = std::filesystem::path(L"source-\u00FC-\u6F22\u5B57");
            config.defaultBackup = std::filesystem::path(L"backup-\u00F6-\u6587\u4EF6");
            config.save();
            const auto reloaded = Application::Config::load(file);
            require(reloaded.workerCount == 2 && reloaded.defaultSource == config.defaultSource &&
                reloaded.defaultBackup == config.defaultBackup && reloaded.schedulingPolicy == "fcfs",
                "Configuration did not persist across reload");
            std::filesystem::remove_all(root);
        }

        void testConcurrentStress()
        {
            for (int pass = 0; pass < 8; ++pass)
            {
                std::atomic_int completed{0};
                std::vector<Concurrency::Task> tasks;
                for (int i = 0; i < 300; ++i)
                    tasks.push_back({{static_cast<std::uint64_t>(i), i % 11}, [&completed] { ++completed; }});
                const auto run = Concurrency::ConcurrencyManager::run(std::move(tasks), 8,
                    pass % 2 ? Scheduling::Policy::Priority : Scheduling::Policy::FCFS);
                require(run.ok() && run.completed == 300 && completed == 300,
                    "Concurrent queue lost or duplicated a task under stress");
            }
            const auto empty = Concurrency::ConcurrencyManager::run({}, 4, Scheduling::Policy::FCFS);
            require(empty.ok() && empty.completed == 0, "Empty worker run was not handled");
        }
        void testShaDetection()
        {
            const auto root = uniqueTemp("hash_detect"); std::filesystem::create_directories(root);
            { std::ofstream f(root / "a"); f << "one"; } { std::ofstream f(root / "b"); f << "two"; }
            require(Integrity::IntegrityManager::sha256(root / "a") != Integrity::IntegrityManager::sha256(root / "b"), "SHA-256 did not distinguish inputs");
            std::filesystem::remove_all(root);
        }
    }

    int runAll(std::ostream& output)
    {
        int failures = 0;
        const auto run = [&](const char* name, auto test)
        {
            try { test(); output << "[PASS] " << name << '\n'; }
            catch (const std::exception& error) { ++failures; output << "[FAIL] " << name << ": " << error.what() << '\n'; }
        };
        run("SHA-256 known vector", testSha256);
        run("Thread-safe queue", testQueue);
        run("Producer-consumer concurrency", testProducerConsumer);
        run("FCFS scheduling", [] { auto r=Scheduling::order({{2,0},{1,0}}, Scheduling::Policy::FCFS); require(r[0].sequence==1,"FCFS ordering failed"); });
        run("Priority scheduling", [] { auto r=Scheduling::order({{1,1},{2,5}}, Scheduling::Policy::Priority); require(r[0].sequence==2,"Priority ordering failed"); });
        run("Worker error handling", testWorkerErrors);
        run("Backup, restore and history", testBackupRestoreHistory);
        run("Restore overwrites modified source", testRestoreOverwritesModifiedSource);
        run("Case-insensitive Windows integrity paths", testIntegrityCaseInsensitivePaths);
        run("Denied source file access", testDeniedSourceFile);
        run("Incremental backup", testIncrementalBackup);
        run("SHA-256 content detection", testShaDetection);
        run("File scanner", testFileScanner);
        run("Configuration and logger", testConfigurationAndLogger);
        run("Error handling", testWorkerErrors);
        run("Edge cases", testEdgeCases);
        run("History persistence", testHistoryPersistence);
        run("Runtime configuration", testConfigRuntime);
        run("Concurrent stress", testConcurrentStress);
        return failures;
    }

    int runTest(const std::string& name, std::ostream& output)
    {
        try
        {
            if (name == "backup") testBackup();
            else if (name == "file_scanner") testFileScanner();
            else if (name == "incremental") testIncrementalBackup();
            else if (name == "restore") testRestore();
            else if (name == "restore_overwrite") testRestoreOverwritesModifiedSource();
            else if (name == "integrity_case") testIntegrityCaseInsensitivePaths();
            else if (name == "access_denied") testDeniedSourceFile();
            else if (name == "history") testHistory();
            else if (name == "sha256") testSha256();
            else if (name == "queue") testQueue();
            else if (name == "producer_consumer") testProducerConsumer();
            else if (name == "fcfs") { const auto r=Scheduling::order({{2,0},{1,0}}, Scheduling::Policy::FCFS); require(r[0].sequence==1,"FCFS ordering failed"); }
            else if (name == "priority") { const auto r=Scheduling::order({{1,1},{2,5}}, Scheduling::Policy::Priority); require(r[0].sequence==2,"Priority ordering failed"); }
            else if (name == "configuration_logging") testConfigurationAndLogger();
            else if (name == "error_handling") testWorkerErrors();
            else if (name == "edge_cases") testEdgeCases();
            else if (name == "history_persistence") testHistoryPersistence();
            else if (name == "config_runtime") testConfigRuntime();
            else if (name == "concurrent_stress") testConcurrentStress();
            else throw std::runtime_error("Unknown test: " + name);
            output << "[PASS] " << name << '\n'; return 0;
        }
        catch (const std::exception& error) { output << "[FAIL] " << name << ": " << error.what() << '\n'; return 1; }
    }
}
