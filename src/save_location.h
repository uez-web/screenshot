#pragma once

namespace save_location {
inline std::wstring folder;
constexpr wchar_t valueName[] = L"ScreenshotSaveFolder";

inline std::wstring defaultFolder(const wchar_t *name = L"VeilShot") {
    wchar_t executable[MAX_PATH]{};
    const DWORD length = GetModuleFileNameW(nullptr, executable, ARRAYSIZE(executable));
    if (!length || length >= ARRAYSIZE(executable)) return {};
    std::wstring path(executable, length);
    const auto slash = path.find_last_of(L'\\');
    if (slash == std::wstring::npos) return {};
    return path.substr(0, slash + 1) + name;
}

inline bool ensureFolder(const std::wstring &path) {
    if (path.empty()) return false;
    if (CreateDirectoryW(path.c_str(), nullptr)) return true;
    const DWORD attributes = GetFileAttributesW(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY);
}

inline bool canWriteFolder(const std::wstring &path) {
    wchar_t probe[MAX_PATH]{};
    return ensureFolder(path) && GetTempFileNameW(path.c_str(), L"SCR", 0, probe) && DeleteFileW(probe);
}

inline void load() {
    wchar_t choice[MAX_PATH]{};
    DWORD bytes = sizeof(choice);
    if (RegGetValueW(HKEY_CURRENT_USER, settingsPath, valueName, RRF_RT_REG_SZ,
                     nullptr, choice, &bytes) == ERROR_SUCCESS && *choice) {
        folder = choice;
    } else {
        folder = defaultFolder();
    }
    ensureFolder(folder);
}

inline const wchar_t *initialDirectory() {
    return ensureFolder(folder) ? folder.c_str() : nullptr;
}

inline bool set(const std::wstring &path) {
    if (!ensureFolder(path) || RegSetKeyValueW(HKEY_CURRENT_USER, settingsPath, valueName, REG_SZ, path.c_str(),
                                               DWORD((path.size() + 1) * sizeof(wchar_t))) != ERROR_SUCCESS)
        return false;
    folder = path;
    return true;
}
}
