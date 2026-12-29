// Kept apart from raylib because windows.h and raylib.h define the same names.
#include "file_dialog.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>
#else
#include <atomic>
#include <csignal>
#include <cstdlib>
#endif

namespace av {
#ifdef _WIN32
static std::string utf8(const std::wstring& w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}
FILE* fopenUtf8(const std::string& path) {
    int n = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0);
    std::wstring w(n > 0 ? n : 1, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, &w[0], n);
    return _wfopen(w.c_str(), L"rb");
}
std::string settingsFolder() {
    const wchar_t* a = _wgetenv(L"APPDATA");
    return a && *a ? utf8(a) + "\\audio-visualizer" : std::string();
}
void closeAudioFilesDialog() {}   // Windows closes it together with the app
std::vector<std::string> openAudioFilesDialog() {
    std::vector<wchar_t> buf(65536, 0);
    OPENFILENAMEW o{};
    o.lStructSize = sizeof o;
    o.lpstrFilter = L"Audio files (MP3, WAV, FLAC)\0*.mp3;*.wav;*.flac\0All files\0*.*\0";
    o.lpstrFile = buf.data();
    o.nMaxFile = (DWORD)buf.size();
    o.Flags = OFN_ALLOWMULTISELECT | OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
    std::vector<std::string> out;
    if (!GetOpenFileNameW(&o)) return out;
    std::wstring first = buf.data();                    // one file, or the folder then each name
    const wchar_t* p = buf.data() + first.size() + 1;
    if (!*p) { out.push_back(utf8(first)); return out; }
    if (first.back() != L'\\') first += L'\\';
    for (; *p; p += wcslen(p) + 1) out.push_back(utf8(first + p));
    return out;
}
#else
FILE* fopenUtf8(const std::string& path) { return fopen(path.c_str(), "rb"); }
std::string settingsFolder() {
    const char* x = getenv("XDG_CONFIG_HOME"); const char* h = getenv("HOME");
    if (x && *x == '/') return std::string(x) + "/audio-visualizer";
    return h && *h ? std::string(h) + "/.config/audio-visualizer" : std::string();
}
static std::atomic<int> dialogPid{0};
void closeAudioFilesDialog() { if (int pid = dialogPid.exchange(0)) kill(pid, SIGTERM); }
std::vector<std::string> openAudioFilesDialog() {
    // The shell prints its process id, then turns into the dialog, so the dialog can be closed with the app.
    // Fixed command text, nothing from the user goes into it.
    const char* cmd =
        "echo $$; if command -v zenity >/dev/null 2>&1; then "
        "exec zenity --file-selection --multiple --separator='\n' --title='Open audio files' "
        "--file-filter='Audio files | *.mp3 *.MP3 *.wav *.WAV *.flac *.FLAC' 2>/dev/null; "
        "elif command -v kdialog >/dev/null 2>&1; then "
        "exec kdialog --getopenfilename --multiple --separate-output . '*.mp3 *.MP3 *.wav *.WAV *.flac *.FLAC' 2>/dev/null; "
        "else echo '!none'; fi";
    std::vector<std::string> out;
    FILE* f = popen(cmd, "r");
    if (!f) return {"!none"};
    std::string line; bool first = true;
    for (int c; (c = fgetc(f)) != EOF;) {
        if (c == '\n' && first) { dialogPid = std::atoi(line.c_str()); line.clear(); first = false; }
        else if (c == '\n') { if (!line.empty()) out.push_back(line); line.clear(); }
        else line += (char)c;
    }
    if (!line.empty()) out.push_back(line);
    dialogPid = 0;
    pclose(f);
    return out;
}
#endif
} // namespace av
