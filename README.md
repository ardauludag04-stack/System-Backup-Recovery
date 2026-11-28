# System Backup & Recovery

A Windows desktop backup application developed for the COME 361 Operating Systems project. The existing C++20 modules provide the backup, restore, SHA-256 verification, history, scanning, and producer-consumer scheduling. The project builds both a native Windows GUI and a command-line interface from the same core library.

## Requirements

- Windows 10 or Windows 11, x64
- Visual Studio with **Desktop development with C++**, an MSVC C++20 toolset, and a Windows SDK
- CMake 3.21 or newer
- Ninja (included with the Visual Studio CMake components)
- C++20 capable MSVC

The application uses the Windows CNG/Bcrypt API for SHA-256 and the Windows SDK for its native GUI. It does not require Qt or any separately downloaded GUI framework.

## Fresh clone build

Open **Developer PowerShell for Visual Studio** (or a Visual Studio Developer Command Prompt), clone the repository, and run these commands from the repository root:

```powershell
git clone <repository-url> SystemBackupRecovery
cd SystemBackupRecovery
cmake --preset x64-debug
cmake --build --preset x64-debug
ctest --preset x64-debug
```

The preset selects Ninja, x64, and Debug. Starting in the Visual Studio Developer environment makes the selected MSVC compiler, linker, SDK, and Ninja available to CMake. No compiler path or machine-specific directory is stored in the project.

The build creates:

- `out/build/x64-debug/SystemBackupRecoveryGUI.exe` — desktop application
- `out/build/x64-debug/SystemBackupRecovery.exe` — CLI
- `out/build/x64-debug/SystemBackupRecoveryTests.exe` — test runner

The root `CMakeLists.txt` is the canonical build. The historical `SystemBackupRecovery/CMakeLists.txt` forwards to the same root targets. The Visual Studio solution builds the CLI project; use the CMake preset or open the repository as a CMake folder in Visual Studio to build the GUI target.

The checked-in Visual Studio project files currently request the v145 toolset (Visual Studio 2026). A Visual Studio 2022 installation can use the CMake/Ninja workflow when its installed MSVC toolset supports C++20; the `.vcxproj` workflow requires v145 unless those project files are retargeted.

`BackupRecovery2/` is a historical, separate implementation and is not part of the maintained CMake or Visual Studio solution targets. It uses an older C++17 code path and hard-coded sample paths; do not use that copy for real backup or recovery operations.

## Desktop application

Launch `SystemBackupRecoveryGUI.exe`. Choose the source and destination with **Browse...** or enter paths directly.

- **Full backup** copies the selected source tree, including empty directories.
- **Incremental** compares file contents with SHA-256 and updates changed files. It also updates changed last-write timestamps.
- **Restore** copies the backup in Destination into the restore target in Source. Restore merges files into Source and preserves empty directories; it does not delete files already in Source that are absent from the backup.
- **Verify integrity** compares source files with the backup, reporting missing, modified, unreadable, and extra files.
- **Scheduling** selects FCFS or Priority for concurrent backup tasks. The worker count can be set from 1 to 256.
- **Backup history** lists recent full, incremental, restore, and verify operations. Use Refresh to reread persistent history.
- The progress bar reports backup task progress. Operation status and failures appear below it.
- **Save settings** stores source, destination, scheduling policy, and worker count for the current Windows user.

## Command-line usage

The CLI uses the same core modules as the GUI:

```text
SystemBackupRecovery full <source-folder> <backup-folder>
SystemBackupRecovery incremental <source-folder> <backup-folder>
SystemBackupRecovery full-priority <source-folder> <backup-folder>
SystemBackupRecovery incremental-priority <source-folder> <backup-folder>
SystemBackupRecovery restore <backup-folder> <destination-folder>
SystemBackupRecovery verify <source-folder> <backup-folder>
SystemBackupRecovery scan <source-folder>
SystemBackupRecovery history
```

If a source or destination argument is omitted, the CLI uses the saved defaults when available. Paths with spaces should be quoted.

## Configuration and data

Per-user settings are stored at `%APPDATA%\SystemBackupRecovery\app.conf` (falling back to `%LOCALAPPDATA%` if needed). History and logs default beside that file in `backup_history.tsv` and `logs\application.log`. Relative `history` and `log` values in a configuration file are resolved relative to that file, so the program does not depend on the current working directory or the developer's checkout path.

The configuration keys are `source`, `backup`, `history`, `log`, `workers`, and `policy` (`fcfs` or `priority`). The GUI saves settings to the per-user configuration file. The history reader accepts both the older project history format and escaped version 2 records.

## Architecture

| Module | Responsibility |
| --- | --- |
| `BackupManager` | Scans the source, builds scheduled work, runs full/incremental backup tasks, reports progress, and rejects overlapping source/destination paths. |
| `FileScanner` | Enumerates regular files and directories; symbolic links are skipped to avoid copying outside the chosen tree. |
| `ConcurrencyManager` / `ThreadSafeQueue` | Producer-consumer task queue, worker threads, task completion counts, and isolated worker errors. |
| `SchedulingManager` | Stable FCFS and descending-priority ordering before work is queued. |
| `FileManager` | Copies to a same-directory temporary file and atomically replaces the destination; preserves last-write time. |
| `RecoveryManager` | Restores files and empty directories while preventing source/destination overlap. |
| `IntegrityManager` | Streams SHA-256 through Windows CNG and reports matching, missing, modified, unreadable, and extra files. |
| `HistoryManager` | Appends persistent escaped records and reads legacy project history. |
| `Config` / `Logger` | Per-user configuration, path resolution, settings persistence, and timestamped logs. |
| `src/gui/Main.cpp` | Native Win32 dashboard that invokes the same backup, restore, integrity, history, and configuration modules. |

## Operating-system concepts demonstrated

- Producer-consumer coordination with a condition-variable-backed synchronized queue
- Worker threads, mutexes, atomics, thread joining, and exception isolation
- FCFS and Priority scheduling of backup jobs
- Recursive filesystem traversal and metadata handling
- Atomic file replacement and safe source/destination validation
- Persistent application state and structured error logging
- Cryptographic hashing for end-to-end content verification

## Verification

The CTest suite contains 19 tests covering backup, incremental updates, restore (including overwriting a modified source file), persistent history, SHA-256, queue shutdown/draining, producer-consumer behavior, both schedulers, scanning, configuration/logging, error handling, and edge/stress cases. Edge coverage includes empty folders, nested folders, a 4 MiB file, same-size content edits with unchanged timestamps, missing and extra files, case-only filename changes, denied source-file access, invalid and overlapping paths, restore behavior, and repeated concurrent task batches.

Run the complete suite with `ctest --preset x64-debug`. Tests write fixtures under the system temporary directory and remove their own fixtures.

## Known limitations

- Backups are uncompressed and unencrypted; they do not create historical snapshots or retain old versions of overwritten files.
- A full backup updates files present in the source but intentionally leaves destination-only files in place. Verify reports these as extra; restore is a merge and also leaves destination-only files untouched.
- Verification compares file contents, not empty-directory-only differences.
- Symbolic links are skipped. ACLs, alternate data streams, and other Windows-specific metadata are not copied; last-write timestamps are preserved.
- A GUI window is built as part of CMake. The CTest suite verifies the modules it calls; it does not automate Windows control interactions.
- The current storage backend is local filesystem only. There is no scheduling service, cloud target, encryption, compression, or retention policy.
