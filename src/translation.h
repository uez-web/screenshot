#pragma once
#include <windows.h>
#include <algorithm>
#include <string>
#include <stdexcept>
#include <thread>
#include <sstream>
#include <vector>
#include "image_bounds.h"
#include "localization.h"

namespace translation {
inline constexpr wchar_t resultHeading[] = L"Translation\n";
inline std::wstring directory() {
    std::wstring path(32768, L'\0');
    DWORD length = GetModuleFileNameW(nullptr, path.data(), DWORD(path.size()));
    if (!length || length >= path.size()) throw std::runtime_error("Executable path unavailable");
    path.resize(length);
    auto slash = path.find_last_of(L'\\');
    if (slash == path.npos) throw std::runtime_error("Executable directory unavailable");
    return path.substr(0, slash + 1) + L"offline\\";
}
inline bool exists(const std::wstring &path) {
    DWORD attributes = GetFileAttributesW(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
}
struct Handle {
    HANDLE h = nullptr;
    Handle() = default;
    Handle(const Handle &) = delete;
    Handle &operator=(const Handle &) = delete;
    ~Handle() {
        close();
    }
    void close() {
        if (h && h != INVALID_HANDLE_VALUE)
            CloseHandle(h);
        h = nullptr;
    }
};
// Both programs consume stdin. Keep the snapshot and recognized text out of temporary files.
inline bool filter(const std::wstring &dir, const wchar_t *exe, const std::wstring &args,
                   const std::string &input, std::string &out, HANDLE cancel = nullptr) {
    if (cancel && WaitForSingleObject(cancel, 0) != WAIT_TIMEOUT)
        return false;
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    Handle inRead, inWrite, outRead, outWrite, errors;
    if (!CreatePipe(&inRead.h, &inWrite.h, &sa, 0) ||
        !CreatePipe(&outRead.h, &outWrite.h, &sa, 0) ||
        !SetHandleInformation(inWrite.h, HANDLE_FLAG_INHERIT, 0) ||
        !SetHandleInformation(outRead.h, HANDLE_FLAG_INHERIT, 0))
        return false;
    errors.h = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                           OPEN_EXISTING, 0, nullptr);
    Handle job, process, primary;
    job.h = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (errors.h == INVALID_HANDLE_VALUE || !job.h ||
        !SetInformationJobObject(job.h, JobObjectExtendedLimitInformation, &limits, sizeof(limits)))
        return false;

    SIZE_T bytes = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &bytes);
    std::vector<BYTE> storage(bytes);
    STARTUPINFOEXW startup{};
    startup.StartupInfo.cb = sizeof(startup);
    startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    startup.StartupInfo.hStdInput = inRead.h;
    startup.StartupInfo.hStdOutput = outWrite.h;
    startup.StartupInfo.hStdError = errors.h;
    startup.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
    HANDLE inherit[] = {inRead.h, outWrite.h, errors.h};
    auto path = dir + exe, cmd = L"\"" + path + L"\" " + args;
    if (!startup.lpAttributeList || !InitializeProcThreadAttributeList(startup.lpAttributeList, 1, 0, &bytes))
        return false;
    PROCESS_INFORMATION pi{};
    BOOL created = UpdateProcThreadAttribute(startup.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                       inherit, sizeof(inherit), nullptr, nullptr) &&
        CreateProcessW(path.c_str(), cmd.data(), nullptr, nullptr, TRUE,
                       CREATE_NO_WINDOW | CREATE_SUSPENDED | EXTENDED_STARTUPINFO_PRESENT | BELOW_NORMAL_PRIORITY_CLASS,
                       nullptr, dir.c_str(), &startup.StartupInfo, &pi);
    DeleteProcThreadAttributeList(startup.lpAttributeList);
    if (!created)
        return false;
    process.h = pi.hProcess;
    primary.h = pi.hThread;
    if (!AssignProcessToJobObject(job.h, process.h)) {
        TerminateProcess(process.h, 1);
        return false;
    }
    if (ResumeThread(primary.h) == DWORD(-1))
        return false;
    inRead.close();
    outWrite.close();
    bool wroteAll = false, readAll = false;
    std::thread writer, watchdog;
    try {
        watchdog = std::thread([&] {
            HANDLE events[] = {process.h, cancel};
            auto status = WaitForMultipleObjects(cancel ? 2 : 1, events, FALSE, 120000);
            // Descendants may still hold pipe handles after their parent exits.
            TerminateJobObject(job.h, status == WAIT_OBJECT_0 ? 0 : 1);
        });
        writer = std::thread([&] {
            size_t offset = 0;
            DWORD n;
            while (offset < input.size() && WriteFile(inWrite.h, input.data() + offset,
                   DWORD(std::min<size_t>(65536, input.size() - offset)), &n, nullptr) && n)
                offset += n;
            wroteAll = offset == input.size();
            inWrite.close();
        });
        char buf[4096];
        DWORD n;
        for (;;) {
            if (!ReadFile(outRead.h, buf, sizeof(buf), &n, nullptr)) {
                readAll = GetLastError() == ERROR_BROKEN_PIPE;
                break;
            }
            if (!n) continue;
            if (out.size() + n > 1024 * 1024) {
                TerminateJobObject(job.h, 1);
                break;
            }
            out.append(buf, n);
        }
    } catch (...) {
        TerminateJobObject(job.h, 1);
    }
    if (writer.joinable()) writer.join();
    if (watchdog.joinable()) watchdog.join();
    DWORD code;
    return wroteAll && readAll && GetExitCodeProcess(process.h, &code) && code == 0 &&
           (!cancel || WaitForSingleObject(cancel, 0) == WAIT_TIMEOUT);
}
enum class Operation { Translate, Extract };

inline std::wstring decodeUtf8(const std::string &text) {
    int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), int(text.size()), nullptr, 0);
    std::wstring result(length, L' ');
    if (length)
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), int(text.size()), result.data(), length);
    return result;
}

inline std::wstring processText(HGLOBAL dib, const std::wstring &dir, bool english, Operation operation,
                                bool *completed = nullptr, HANDLE cancel = nullptr) {
    if (completed) *completed = false;
    const SIZE_T available = GlobalSize(dib);
    if (available < sizeof(BITMAPINFOHEADER))
        return app_language::tr(L"Screenshot data is incomplete.");
    auto header = static_cast<BITMAPINFOHEADER *>(GlobalLock(dib));
    if (!header)
        return app_language::tr(L"Could not read the selection.");
    struct Unlock { HGLOBAL h; ~Unlock() { GlobalUnlock(h); } };
    std::string bmp;
    {
        Unlock unlock{dib};
        DWORD size = image_bounds::dibBytes(*header);
        if (!size || size > available)
            return app_language::tr(L"The screenshot format or dimensions are invalid.");
        BITMAPFILEHEADER file{};
        file.bfType = 0x4d42;
        file.bfOffBits = sizeof(file) + sizeof(*header);
        file.bfSize = sizeof(file) + size;
        bmp.assign(reinterpret_cast<const char *>(&file), sizeof(file));
        bmp.append(reinterpret_cast<const char *>(header), file.bfSize - sizeof(file));
    }
    std::string text;
    if (operation == Operation::Extract && exists(dir + L"veilshot-qr.exe") &&
        filter(dir, L"veilshot-qr.exe", L"", bmp, text, cancel) && !text.empty()) {
        auto decoded = decodeUtf8(text);
        if (!decoded.empty()) {
            if (completed) *completed = true;
            return decoded;
        }
    }
    if (cancel && WaitForSingleObject(cancel, 0) != WAIT_TIMEOUT) return {};
    text.clear();
    const auto models = dir + L"pp-ocrv6\\runtime\\rapidocr\\models\\";
    if (!exists(dir + L"python\\python.exe") || !exists(dir + L"ocr_local.py") ||
        !exists(models + L"PP-OCRv6_det_small.onnx") || !exists(models + L"PP-OCRv6_rec_small.onnx"))
        return app_language::tr(L"The PP-OCRv6 Small offline recognition package is incomplete.");
    const wchar_t *arguments = operation == Operation::Extract ? L"-B ocr_local.py extract"
                                                                : L"-B ocr_local.py article";
    if (!filter(dir, L"python\\python.exe", arguments, bmp, text, cancel)) {
        if (cancel && WaitForSingleObject(cancel, 0) != WAIT_TIMEOUT) return {};
        return app_language::tr(L"Offline recognition failed. Check the PP-OCRv6 Small models and runtime.");
    }
    if (operation == Operation::Extract) {
        auto last = text.find_last_not_of(" \t\r\n\f");
        if (last == std::string::npos)
            return app_language::tr(L"No text was detected in the selection.");
        text.resize(last + 1);
        auto result = decodeUtf8(text);
        if (result.empty()) return app_language::tr(L"Could not read the recognized text.");
        if (completed) *completed = true;
        return result;
    }
    std::istringstream lines(text);
    std::string input, line;
    bool paragraph = false;
    while (std::getline(lines, line)) {
        auto first = line.find_first_not_of(" \t\r\f"), last = line.find_last_not_of(" \t\r\f");
        if (first == std::string::npos) {
            paragraph = true;
            continue;
        }
        if (!input.empty()) {
            if (paragraph)
                input += '\n';
            else if (english)
                input += ' ';
        }
        input += line.substr(first, last - first + 1);
        paragraph = false;
    }
    if (input.empty())
        return app_language::tr(L"No text was detected in the selection.");
    input += '\n';
    const std::wstring modelDir = dir + (english ? L"translate-en_zh-1_9\\" : L"translate-zh_en-1_9\\");
    const bool bundled = exists(dir + L"python\\python.exe") && exists(dir + L"translate_local.py") &&
                         exists(modelDir + L"model\\model.bin") && exists(modelDir + L"sentencepiece.model");
    if (!bundled && (!exists(dir+L"marian-decoder.exe") || !exists(dir+(english?L"en-zh.yml":L"zh-en.yml"))))
        return app_language::tr(L"The offline model for this translation direction is not installed.");
    std::string output;
    if (!filter(dir, bundled ? L"python\\python.exe" : L"marian-decoder.exe",
                bundled ? (english ? L"-B translate_local.py en_zh" : L"-B translate_local.py zh_en") :
                (english ? L"-c en-zh.yml --cpu-threads 1" : L"-c zh-en.yml --cpu-threads 1"), input,
                output, cancel))
        return app_language::tr(L"Translation failed. Check the model for this language direction.");
    auto result = decodeUtf8(output);
    if (result.empty())
        return app_language::tr(L"The translation engine returned no usable text.");
    if (completed) *completed = true;
    return std::wstring(resultHeading) + result;
}
} // namespace translation
