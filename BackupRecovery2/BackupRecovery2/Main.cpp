#include <iostream>
#include <filesystem>
#include "IntegrityManager.h"
#include "BackupManager.h"
#include "RecoveryManager.h"

using namespace std;

int main()
{
    cout << "Starting incremental backup..." << endl;


    bool backupResult =
        Backup::BackupManager::createIncrementalBackup(
            "C:/BackupTest/Source",
            "C:/BackupTest/Backup"
        );


    if (backupResult)
    {
        cout << "Incremental backup completed!" << endl;
    }
    else
    {
        cout << "Incremental backup failed!" << endl;
        return 1;
    }



    cout << endl;

    cout << "Starting recovery..." << endl;


    bool recoveryResult =
        Recovery::RecoveryManager::restoreBackup(
            "C:/BackupTest/Backup",
            "C:/BackupTest/Recovered"
        );


    if (recoveryResult)
    {
        cout << "Recovery successful!" << endl;
    }
    else
    {
        cout << "Recovery failed!" << endl;
    }
    
    cout << endl;

    cout << "Starting integrity check..." << endl;


    bool integrityResult =
        Integrity::IntegrityManager::verifyBackupIntegrity(
            "C:/BackupTest/Source",
            "C:/BackupTest/Backup"
        );


    if (integrityResult)
    {
        cout << endl;
        cout << "All files passed integrity check!"
            << endl;
    }
    else
    {
        cout << endl;
        cout << "Integrity check failed!"
            << endl;
    }

    return 0;
}