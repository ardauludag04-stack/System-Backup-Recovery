#include "TestSuite.h"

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

#include <atomic>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <chrono>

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
            require(std::filesystem::file_size(root / "app.log") > 0, "Logger did not persist messages");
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
        run("Incremental backup", testIncrementalBackup);
        run("SHA-256 content detection", testShaDetection);
        run("File scanner", testFileScanner);
        run("Configuration and logger", testConfigurationAndLogger);
        run("Error handling", testWorkerErrors);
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
            else if (name == "history") testHistory();
            else if (name == "sha256") testSha256();
            else if (name == "queue") testQueue();
            else if (name == "producer_consumer") testProducerConsumer();
            else if (name == "fcfs") { const auto r=Scheduling::order({{2,0},{1,0}}, Scheduling::Policy::FCFS); require(r[0].sequence==1,"FCFS ordering failed"); }
            else if (name == "priority") { const auto r=Scheduling::order({{1,1},{2,5}}, Scheduling::Policy::Priority); require(r[0].sequence==2,"Priority ordering failed"); }
            else if (name == "configuration_logging") testConfigurationAndLogger();
            else if (name == "error_handling") testWorkerErrors();
            else throw std::runtime_error("Unknown test: " + name);
            output << "[PASS] " << name << '\n'; return 0;
        }
        catch (const std::exception& error) { output << "[FAIL] " << name << ": " << error.what() << '\n'; return 1; }
    }
}
