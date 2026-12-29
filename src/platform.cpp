#include "platform.h"
#ifdef _WIN32
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#else
#include <cstdio>
#include <sys/wait.h>
#endif

namespace av {
#ifdef _WIN32
static std::string utf8(const wchar_t* w) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return {};
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr);
    s.resize(n - 1);
    return s;
}
std::vector<std::string> utf8Args(int, char**) {
    int n = 0; std::vector<std::string> out;
    if (wchar_t** w = CommandLineToArgvW(GetCommandLineW(), &n)) {
        for (int i = 1; i < n; ++i) out.push_back(utf8(w[i]));
        LocalFree(w);
    }
    return out;
}
std::string chooseAudioFile(std::string&) {
    wchar_t path[4096] = L"";
    OPENFILENAMEW o{}; o.lStructSize = sizeof o;
    o.lpstrFilter = L"Audio (MP3, WAV, FLAC)\0*.mp3;*.wav;*.flac\0All files\0*.*\0";
    o.lpstrFile = path; o.nMaxFile = 4096;
    o.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;
    return GetOpenFileNameW(&o) ? utf8(path) : std::string();
}
#else
std::vector<std::string> utf8Args(int argc, char** argv) { return {argv + 1, argv + argc}; }
std::string chooseAudioFile(std::string& problem) {
    // Use whichever desktop file dialog is installed.
    const char* cmds[] = {
        "zenity --file-selection --title='Open audio' --file-filter='Audio | *.mp3 *.MP3 *.wav *.WAV *.flac *.FLAC' 2>/dev/null",
        "kdialog --getopenfilename . 'Audio (*.mp3 *.MP3 *.wav *.WAV *.flac *.FLAC)' 2>/dev/null"};
    for (const char* c : cmds) {
        FILE* f = popen(c, "r");
        if (!f) continue;
        std::string s; char b[512];
        while (fgets(b, sizeof b, f)) s += b;
        const int st = pclose(f);
        if (WIFEXITED(st) && WEXITSTATUS(st) == 127) continue;   // not installed
        while (!s.empty() && s.back() == '\n') s.pop_back();
        return s;
    }
    problem = "No file dialog found (zenity or kdialog). Drag a file onto the window instead.";
    return {};
}
#endif
}
