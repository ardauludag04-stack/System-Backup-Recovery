#include <iostream>
#include <fstream>
#include <vector>
#include <string>

#include "HistoryManager.h"

using namespace std;

struct BackupRecord
{
    string source;
    string destination;
};

vector<BackupRecord> history;

void AddHistory(const string& source, const string& destination)
{
    BackupRecord record;

    record.source = source;
    record.destination = destination;

    history.push_back(record);

    ofstream file("config/backup_history.txt", ios::app);

    if (file)
    {
        file << source << " -> " << destination << "\n";
        file.close();
    }
}

void ShowHistory()
{
    cout << "\nBackup History:\n";
    cout << "---------------\n";

    // Eğer program yeni açıldıysa geçmişi dosyadan oku
    if (history.empty())
    {
        ifstream file("config/backup_history.txt");

        if (file)
        {
            string line;

            while (getline(file, line))
            {
                size_t separator = line.find(" -> ");

                if (separator != string::npos)
                {
                    BackupRecord record;

                    record.source = line.substr(0, separator);
                    record.destination = line.substr(separator + 4);

                    history.push_back(record);
                }
            }

            file.close();
        }
    }

    if (history.empty())
    {
        cout << "No backup history found.\n";
        return;
    }

    for (int i = 0; i < history.size(); i++)
    {
        cout << i + 1 << ". "
            << history[i].source
            << " -> "
            << history[i].destination
            << "\n";
    }
}