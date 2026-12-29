// The parts of file handling that differ between Windows and Linux.
#pragma once
#include <cstdio>
#include <string>
#include <vector>
namespace av {
std::vector<std::string> openAudioFilesDialog();   // blocks; "!none" if no dialog program is installed
void closeAudioFilesDialog();                   // closes it if it is open; safe to call any time
std::string settingsFolder();                  // where this user's settings go, empty if unknown
FILE* fopenUtf8(const std::string& path);          // for reading
}
