#include "IntegrityManager.h"
#include "FileScanner.h"

#include <fstream>
#include <iostream>

using namespace std;


namespace Integrity
{

    string IntegrityManager::calculateHash(
        const filesystem::path& file)
    {
        ifstream input(file, ios::binary);

        if (!input)
        {
            return "";
        }


        unsigned long long hash = 0;

        char c;

        while (input.get(c))
        {
            hash = hash * 31 +
                static_cast<unsigned char>(c);
        }


        return to_string(hash);
    }




    bool IntegrityManager::verifyBackupIntegrity(
        const filesystem::path& source,
        const filesystem::path& backup)
    {
        try
        {
            if (!filesystem::exists(source) ||
                !filesystem::is_directory(source))
            {
                cout << "Source folder does not exist!"
                    << endl;

                return false;
            }


            if (!filesystem::exists(backup) ||
                !filesystem::is_directory(backup))
            {
                cout << "Backup folder does not exist!"
                    << endl;

                return false;
            }



            bool integrityOK = true;



            Backup::FileScanner::scan(
                source,
                [&](const filesystem::path& file)
                {

                    filesystem::path relativePath =
                        filesystem::relative(
                            file,
                            source
                        );


                    filesystem::path backupFile =
                        backup / relativePath;



                    cout << endl;

                    cout << "Checking: "
                        << relativePath.string()
                        << endl;



                    if (!filesystem::exists(backupFile))
                    {
                        cout << "Missing in backup!"
                            << endl;

                        integrityOK = false;

                        return;
                    }



                    string sourceHash =
                        calculateHash(file);


                    string backupHash =
                        calculateHash(backupFile);



                    cout << "Source Hash: "
                        << sourceHash
                        << endl;


                    cout << "Backup Hash: "
                        << backupHash
                        << endl;



                    if (sourceHash == backupHash)
                    {
                        cout << "Integrity OK"
                            << endl;
                    }
                    else
                    {
                        cout << "Integrity FAILED"
                            << endl;

                        integrityOK = false;
                    }

                }
            );



            return integrityOK;

        }
        catch (const exception& e)
        {
            cout << "Integrity error: "
                << e.what()
                << endl;

            return false;
        }
    }

}