#include <iostream>
#include "BackupManager.h"
#include "RecoveryManager.h"
#include "HistoryManager.h"

using namespace std;

int main()
{
    int choice = 0;

    while (choice != 4)
    {
        cout << "\n=============================\n";
        cout << " System Backup & Recovery\n";
        cout << "=============================\n\n";

        cout << "1. Create Backup\n";
        cout << "2. Restore Backup\n";
        cout << "3. View Backup History\n";
        cout << "4. Exit\n\n";

        cout << "Select an option: ";
        cin >> choice;

        switch (choice)
        {
        case 1:
            CreateBackup();
            break;

        case 2:
            RestoreBackup();
            break;

        case 3:
			ShowHistory();
            break;

        case 4:
            cout << "\nProgram closed.\n";
            break;

        default:
            cout << "\nInvalid option.\n";
        }
    }

    return 0;
}