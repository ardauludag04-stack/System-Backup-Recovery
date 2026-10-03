#include <iostream>
#include <fstream>

#include "FileManager.h"

using namespace std;

bool CopyFile(string source, string destination)
{
    ifstream src(source, ios::binary);

    if (!src)
    {
        cout << "Source file not found.\n";
        return false;
    }

    ofstream dst(destination, ios::binary);

    if (!dst)
    {
        cout << "Destination file could not be created.\n";
        return false;
    }

    string content;

    while (getline(src, content))
    {
        dst << content << "\n";
    }

    src.close();
    dst.close();

    cout << "File copied successfully.\n";

    return true;
}