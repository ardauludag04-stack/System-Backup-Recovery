// ConsoleApplication1.cpp : This file contains the 'main' function. Program execution begins and ends there.
//
#include <filesystem>

#include <iostream>
#include "BackupManager.h"

using namespace std;

int main()
{
    cout<< "Starting incremental backup..." << endl;

    bool result = Backup::BackupManager::createIncrementalBackup(
        "C:/BackupTest/Source",
        "C:/BackupTest/Backup"
    );

    if (result)
    {
        cout << "Incremental backup completed!" << endl;
    }
    else
    {
        cout << "Incremental backup failed!" << endl;
    }

    return 0;
}
