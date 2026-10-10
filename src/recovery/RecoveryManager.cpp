#include <iostream>
#include "RecoveryManager.h"
#include "FileManager.h"

using namespace std;

void RestoreBackup()
{
    cout << "\nStarting Recovery...\n";

    bool result = CopyFile(
        "Backups/example_backup.txt",
        "example.txt"
    );

    if (result)
    {
        cout << "Backup restored successfully.\n";
    }
    else
    {
        cout << "Recovery failed.\n";
    }
}