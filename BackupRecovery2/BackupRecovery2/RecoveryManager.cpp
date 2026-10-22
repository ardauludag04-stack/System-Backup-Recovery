#include "RecoveryManager.h"
#include "FileScanner.h"

#include <filesystem>
#include <iostream>
#include <exception>

using namespace std;

namespace Recovery
{

    bool RecoveryManager::restoreBackup(
        const filesystem::path& backup,
        const filesystem::path& destination)
    {
        try
        {
            // Check backup folder
            if (!filesystem::exists(backup) ||
                !filesystem::is_directory(backup))
            {
                cout << "Error: Backup folder does not exist!"
                    << endl;

                return false;
            }


            // Create destination folder if it does not exist
            filesystem::create_directories(destination);


            bool allFilesRestored = true;


            // Scan all files inside backup folder
            Backup::FileScanner::scan(
                backup,
                [&](const filesystem::path& file)
                {
                    try
                    {
                        // Get relative path from backup folder
                        filesystem::path relativePath =
                            filesystem::relative(
                                file,
                                backup
                            );


                        // Create destination file path
                        filesystem::path target =
                            destination / relativePath;


                        // Create sub-directories
                        filesystem::create_directories(
                            target.parent_path()
                        );


                        // Copy file back
                        filesystem::copy_file(
                            file,
                            target,
                            filesystem::copy_options::overwrite_existing
                        );


                        cout << "Restored: "
                            << relativePath.string()
                            << endl;

                    }
                    catch (const exception& e)
                    {
                        allFilesRestored = false;

                        cout << "Failed to restore: "
                            << file.string()
                            << endl;

                        cout << "Reason: "
                            << e.what()
                            << endl;
                    }

                }
            );


            if (!allFilesRestored)
            {
                cout << "Recovery completed with errors."
                    << endl;

                return false;
            }


            cout << "Recovery completed successfully."
                << endl;


            return true;

        }
        catch (const exception& e)
        {
            cout << "Recovery error: "
                << e.what()
                << endl;

            return false;
        }
    }

}