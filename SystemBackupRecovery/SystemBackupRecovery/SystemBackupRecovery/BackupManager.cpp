#include <iostream>
#include "BackupManager.h"
#include "FileManager.h"

using namespace std;

void CreateBackup()
{
   

    cout << "\nCreating backup...\n";

    bool result = CopyFile(
        "example.txt",
        "Backups/example_backup.txt"
    );

    if (result)
    {
        cout << "Backup completed successfully.\n";
    }
    else
    {
        cout << "Backup failed.\n";
    }
}