#include <windows.h>
#include <filesystem>
#include <vector>

namespace {
HANDLE widgetJob = nullptr;

// A device reset can cause the renderer to relaunch itself. Match the current
// controller by its job membership, so unrelated standalone instances stay open.
BOOL CALLBACK closeController(HWND window, LPARAM job) {
    wchar_t name[64]{};
    if (!GetClassNameW(window, name, ARRAYSIZE(name)) || wcscmp(name, L"GlassMetrics.Main") != 0)
        return TRUE;
    DWORD pid = 0;
    GetWindowThreadProcessId(window, &pid);
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    BOOL owned = FALSE;
    if (process) {
        IsProcessInJob(process, reinterpret_cast<HANDLE>(job), &owned);
        CloseHandle(process);
    }
    if (owned) PostMessageW(window, WM_CLOSE, 0, 0);
    return TRUE;
}

bool startWidgets(HANDLE job, const std::filesystem::path& executable) {
    SIZE_T bytes = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &bytes);
    std::vector<BYTE> storage(bytes);
    STARTUPINFOEXW startup{};
    std::wstring command = L"\"" + executable.wstring() + L"\"";
    const auto directory = executable.parent_path();
    startup.StartupInfo.cb = sizeof(startup);
    startup.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
    if (!InitializeProcThreadAttributeList(startup.lpAttributeList, 1, 0, &bytes)) return false;
    PROCESS_INFORMATION process{};
    // Track device-loss relaunches. Keep the job non-destructive: GlassMetrics
    // can open the user's text editor, which must survive a shell exit.
    bool started = UpdateProcThreadAttribute(startup.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_JOB_LIST,
                                            &job, sizeof(job), nullptr, nullptr)
        && CreateProcessW(executable.c_str(), command.data(), nullptr, nullptr, FALSE,
                          EXTENDED_STARTUPINFO_PRESENT, nullptr, directory.c_str(),
                          &startup.StartupInfo, &process);
    DeleteProcThreadAttributeList(startup.lpAttributeList);
    if (started) {
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }
    return started;
}
}

extern "C" int __cdecl initModuleW(HWND, HINSTANCE instance, LPCWSTR) {
    if (widgetJob) return 0;
    wchar_t path[32768];
    DWORD count = GetModuleFileNameW(instance, path, ARRAYSIZE(path));
    if (!count || count == ARRAYSIZE(path)) return 1;
    HANDLE job = CreateJobObjectW(nullptr, nullptr);
    if (!job) return 1;
    try {
        if (startWidgets(job, std::filesystem::path(path).parent_path() / L"GlassMetrics.exe")) {
            widgetJob = job;
            return 0;
        }
    } catch (...) { /* Never unwind into the LiteStep loader. */ }
    CloseHandle(job);
    return 1;
}

extern "C" void __cdecl quitModule(HINSTANCE) {
    if (!widgetJob) return;
    // Give the widgets a chance to save placement and remove the tray icon.
    const ULONGLONG deadline = GetTickCount64() + 2000;
    do {
        JOBOBJECT_BASIC_ACCOUNTING_INFORMATION info{};
        if (!QueryInformationJobObject(widgetJob, JobObjectBasicAccountingInformation,
                                       &info, sizeof(info), nullptr) || !info.ActiveProcesses) break;
        EnumWindows(closeController, reinterpret_cast<LPARAM>(widgetJob));
        Sleep(40);
    } while (GetTickCount64() < deadline);
    CloseHandle(widgetJob);
    widgetJob = nullptr;
}
