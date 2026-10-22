# System Backup & Recovery

A C++ project for the COME 361 – Operating Systems course. The goal is to build a simple tool for creating backups, restoring files, and keeping a record of backup operations.

## Project Objectives

- Copy selected files or folders to a backup location.
- Support full and incremental backup workflows.
- Restore data from a backup.
- Keep a history of backup operations.
- Practice operating-systems concepts and modular C++ development.

## Technologies

- **Language:** C++
- **IDE / build environment:** Microsoft Visual Studio
- **C++ standard:** C++20 is configured in the CMake project
- **Version control:** Git and GitHub

## Main Modules

The repository contains modules and project files for the following responsibilities:

- **Backup Manager:** coordinates full and incremental backup operations.
- **File Manager:** handles file-copy operations.
- **Recovery Manager:** restores data from a backup.
- **History Manager:** records and displays backup history.
- **Main program:** provides a console menu for accessing available operations.

Some parts of the project are still being integrated. The exact features available depend on which project configuration is built.

## How to Open, Build, and Run

### Using Microsoft Visual Studio

1. Clone or download this repository.
2. Open the solution file:
   `SystemBackupRecovery/SystemBackupRecovery/SystemBackupRecovery.sln`
3. In Visual Studio, select the **x64** platform and the **Debug** configuration.
4. Select **Build > Build Solution** (or press `Ctrl+Shift+B`).
5. If the build succeeds, run the program with **Debug > Start Without Debugging** (or press `Ctrl+F5`).

> **Note:** The project is under active development. If Visual Studio reports missing source files or build errors, check that all source files are present and that the project file paths match the repository structure.

## Current Development Status

The repository includes initial backup, recovery, and history-related code. Integration, testing, and documentation are ongoing. Features should be considered complete only after they have been built and tested successfully.

## Team Work

Team members are developing and integrating separate modules. Module ownership and the next milestone should be agreed upon by the team and recorded before each project meeting.

## Course

**Course:** COME 361 – Operating Systems  
**Project:** System Backup & Recovery
