// The few things that differ between Windows and Linux.
#pragma once
#include <string>
#include <vector>
namespace av {
std::vector<std::string> utf8Args(int argc, char** argv);
std::string chooseAudioFile(std::string& problem);   // blocks; empty if cancelled
}
