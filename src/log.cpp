#include "log.hpp"

#include <windows.h>

#include <dbghelp.h>
#include <objbase.h>
#include <shlobj.h>
#include <signal.h>
#include <tlhelp32.h>

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <exception>
#include <iterator>
#include <mutex>
#include <string>

namespace segah::log {
namespace {

void Emit(const wchar_t* level, const wchar_t* message);

std::wstring CrashDumpPathImpl() {
    static const std::wstring path = [] {
        const std::wstring dir = Directory();
        return dir.empty() ? std::wstring() : dir + L"\\segah-crash.dmp";
    }();
    return path;
}

void EnsureDirectory() {
    static const bool ready = [] {
        const std::wstring dir = Directory();
        if (dir.empty()) {
            return false;
        }
        size_t pos = dir.find(L'\\', 3);
        while (pos != std::wstring::npos) {
            CreateDirectoryW(dir.substr(0, pos).c_str(), nullptr);
            pos = dir.find(L'\\', pos + 1);
        }
        CreateDirectoryW(dir.c_str(), nullptr);
        return true;
    }();
    (void)ready;
}

void RotateIfNeeded() {
    static const bool rotated = [] {
        const std::wstring path = Path();
        if (path.empty()) {
            return true;
        }
        WIN32_FILE_ATTRIBUTE_DATA data{};
        constexpr ULONGLONG kMaxBytes = 512ull * 1024;
        if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data) &&
            (data.nFileSizeHigh != 0 || data.nFileSizeLow > kMaxBytes)) {
            MoveFileExW(path.c_str(), (Directory() + L"\\segah.1.log").c_str(),
                        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
        }
        return true;
    }();
    (void)rotated;
}

void Emit(const wchar_t* level, const wchar_t* message) {
    SYSTEMTIME now{};
    GetLocalTime(&now);
    wchar_t line[2304]{};
    std::swprintf(line, std::size(line),
                  L"[%04u-%02u-%02u %02u:%02u:%02u.%03u] [%s] [pid %lu tid %lu] %s\r\n",
                  now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond,
                  now.wMilliseconds, level, GetCurrentProcessId(), GetCurrentThreadId(), message);
    OutputDebugStringW(line);

    EnsureDirectory();
    RotateIfNeeded();
    const std::wstring path = Path();
    if (path.empty()) {
        return;
    }
    const int utf8Length = WideCharToMultiByte(CP_UTF8, 0, line, -1, nullptr, 0, nullptr,
                                               nullptr);
    if (utf8Length <= 1) {
        return;
    }
    std::string utf8(static_cast<size_t>(utf8Length), '\0');
    WideCharToMultiByte(CP_UTF8, 0, line, -1, utf8.data(), utf8Length, nullptr, nullptr);
    HANDLE file = CreateFileW(path.c_str(), FILE_APPEND_DATA,
                              FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return;
    }
    DWORD written = 0;
    WriteFile(file, utf8.data(), static_cast<DWORD>(utf8.size() - 1), &written, nullptr);
    CloseHandle(file);
}

void Message(const wchar_t* level, const wchar_t* fmt, va_list args) {
    wchar_t buffer[2048]{};
    if (_vsnwprintf_s(buffer, std::size(buffer), _TRUNCATE, fmt, args) < 0) {
        return;
    }
    static std::mutex mutex;
    std::lock_guard<std::mutex> const lock(mutex);
    Emit(level, buffer);
}

wchar_t* CrashBuffer() {
    static wchar_t buffer[32768];
    return buffer;
}

size_t& CrashLength() {
    static size_t length = 0;
    return length;
}

void CrashReset() {
    CrashBuffer()[0] = L'\0';
    CrashLength() = 0;
}

void CrashLine(const wchar_t* fmt, ...) {
    wchar_t* const buffer = CrashBuffer();
    constexpr size_t kCapacity = 32768;
    size_t& length = CrashLength();
    if (length + 1 >= kCapacity) {
        return;
    }
    va_list args;
    va_start(args, fmt);
    const int result =
        _vsnwprintf_s(buffer + length, kCapacity - length, _TRUNCATE, fmt, args);
    va_end(args);
    if (result < 0) {
        buffer[length] = L'\0';
        return;
    }
    length = std::wcslen(buffer);
    if (length + 2 < kCapacity) {
        buffer[length++] = L'\r';
        buffer[length++] = L'\n';
        buffer[length] = L'\0';
    }
}

bool WriteAll(const std::wstring& path, bool append) {
    if (path.empty()) {
        return false;
    }
    const wchar_t* const text = CrashBuffer();
    const size_t length = CrashLength();
    if (length == 0) {
        return false;
    }
    static char utf8[131072];
    const int utf8Length = WideCharToMultiByte(CP_UTF8, 0, text, static_cast<int>(length), utf8,
                                               static_cast<int>(std::size(utf8)), nullptr,
                                               nullptr);
    if (utf8Length <= 0) {
        return false;
    }
    HANDLE file = CreateFileW(path.c_str(), append ? FILE_APPEND_DATA : GENERIC_WRITE,
                              FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                              append ? OPEN_ALWAYS : CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL,
                              nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    DWORD written = 0;
    const BOOL ok = WriteFile(file, utf8, static_cast<DWORD>(utf8Length), &written, nullptr);
    FlushFileBuffers(file);
    CloseHandle(file);
    return ok != FALSE && written == static_cast<DWORD>(utf8Length);
}

#if defined(_M_X64) || defined(_M_AMD64)
constexpr DWORD kMachine = IMAGE_FILE_MACHINE_AMD64;
#elif defined(_M_ARM64)
constexpr DWORD kMachine = IMAGE_FILE_MACHINE_ARM64;
#else
constexpr DWORD kMachine = IMAGE_FILE_MACHINE_I386;
#endif

void DescribeModule(DWORD64 address, wchar_t* name, size_t nameCapacity, DWORD64& offset) {
    offset = 0;
    if (nameCapacity > 0) {
        name[0] = L'\0';
    }
    if (address == 0) {
        return;
    }
    HMODULE module = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                               GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(address), &module) == 0 ||
        module == nullptr) {
        return;
    }
    wchar_t path[1024]{};
    const DWORD length = GetModuleFileNameW(module, path, static_cast<DWORD>(std::size(path)));
    if (length > 0) {
        wcsncpy_s(name, nameCapacity, path, _TRUNCATE);
    }
    offset = address - reinterpret_cast<DWORD64>(module);
}

struct DbgHelp {
    HMODULE module = nullptr;
    BOOL(WINAPI* symInitializeW)(HANDLE, PCWSTR, BOOL) = nullptr;
    DWORD(WINAPI* symSetOptions)(DWORD) = nullptr;
    BOOL(WINAPI* symFromAddrW)(HANDLE, DWORD64, DWORD64*, PSYMBOL_INFOW) = nullptr;
    BOOL(WINAPI* symGetLineFromAddrW64)(HANDLE, DWORD64, PDWORD, PIMAGEHLP_LINEW64) = nullptr;
    PVOID(WINAPI* symFunctionTableAccess64)(HANDLE, DWORD64) = nullptr;
    DWORD64(WINAPI* symGetModuleBase64)(HANDLE, DWORD64) = nullptr;
    BOOL(WINAPI* stackWalk64)(DWORD, HANDLE, HANDLE, LPSTACKFRAME64, PVOID,
                              PREAD_PROCESS_MEMORY_ROUTINE64,
                              PFUNCTION_TABLE_ACCESS_ROUTINE64, PGET_MODULE_BASE_ROUTINE64,
                              PTRANSLATE_ADDRESS_ROUTINE64) = nullptr;
    BOOL(WINAPI* miniDumpWriteDump)(HANDLE, DWORD, HANDLE, MINIDUMP_TYPE,
                                    PMINIDUMP_EXCEPTION_INFORMATION,
                                    PMINIDUMP_USER_STREAM_INFORMATION,
                                    PMINIDUMP_CALLBACK_INFORMATION) = nullptr;
    bool valid = false;
};

DbgHelp LoadDbgHelp() {
    DbgHelp api;
    api.module = LoadLibraryW(L"dbghelp.dll");
    if (api.module == nullptr) {
        return api;
    }
    api.symInitializeW = reinterpret_cast<decltype(api.symInitializeW)>(
        GetProcAddress(api.module, "SymInitializeW"));
    api.symSetOptions = reinterpret_cast<decltype(api.symSetOptions)>(
        GetProcAddress(api.module, "SymSetOptions"));
    api.symFromAddrW = reinterpret_cast<decltype(api.symFromAddrW)>(
        GetProcAddress(api.module, "SymFromAddrW"));
    api.symGetLineFromAddrW64 = reinterpret_cast<decltype(api.symGetLineFromAddrW64)>(
        GetProcAddress(api.module, "SymGetLineFromAddrW64"));
    api.symFunctionTableAccess64 = reinterpret_cast<decltype(api.symFunctionTableAccess64)>(
        GetProcAddress(api.module, "SymFunctionTableAccess64"));
    api.symGetModuleBase64 = reinterpret_cast<decltype(api.symGetModuleBase64)>(
        GetProcAddress(api.module, "SymGetModuleBase64"));
    api.stackWalk64 =
        reinterpret_cast<decltype(api.stackWalk64)>(GetProcAddress(api.module, "StackWalk64"));
    api.miniDumpWriteDump = reinterpret_cast<decltype(api.miniDumpWriteDump)>(
        GetProcAddress(api.module, "MiniDumpWriteDump"));
    api.valid = api.symInitializeW != nullptr && api.symFromAddrW != nullptr &&
                api.symFunctionTableAccess64 != nullptr && api.symGetModuleBase64 != nullptr &&
                api.stackWalk64 != nullptr;
    return api;
}

bool WriteMiniDump(DbgHelp& api, EXCEPTION_POINTERS* pointers, DWORD threadId) {
    if (api.miniDumpWriteDump == nullptr) {
        return false;
    }
    const std::wstring path = CrashDumpPathImpl();
    if (path.empty()) {
        return false;
    }
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    MINIDUMP_EXCEPTION_INFORMATION info{};
    info.ThreadId = threadId;
    info.ExceptionPointers = pointers;
    info.ClientPointers = FALSE;
    const auto type = static_cast<MINIDUMP_TYPE>(MiniDumpNormal | MiniDumpWithThreadInfo);
    const BOOL ok = api.miniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), file, type,
                                          pointers != nullptr ? &info : nullptr, nullptr,
                                          nullptr);
    CloseHandle(file);
    return ok != FALSE;
}

void WriteReport(const wchar_t* reason, EXCEPTION_POINTERS* pointers, DWORD threadId) {
    static volatile LONG busy = 0;
    if (InterlockedCompareExchange(&busy, 1, 0) != 0) {
        return;
    }
    EnsureDirectory();
    CrashReset();
    DbgHelp api = LoadDbgHelp();

    SYSTEMTIME now{};
    GetLocalTime(&now);
    CrashLine(L"==================== CRASH ====================");
    CrashLine(L"time: %04u-%02u-%02u %02u:%02u:%02u.%03u (local)", now.wYear, now.wMonth,
              now.wDay, now.wHour, now.wMinute, now.wSecond, now.wMilliseconds);
    CrashLine(L"reason: %s", reason != nullptr ? reason : L"(none)");
    CrashLine(L"process: pid=%lu tid=%lu", GetCurrentProcessId(), threadId);

    wchar_t exePath[1024]{};
    const DWORD exeLength =
        GetModuleFileNameW(nullptr, exePath, static_cast<DWORD>(std::size(exePath)));
    CrashLine(L"exe: %s", exeLength > 0 ? exePath : L"(unknown)");
    const wchar_t* const commandLine = GetCommandLineW();
    CrashLine(L"command line: %s", commandLine != nullptr ? commandLine : L"(unknown)");

    using RtlGetVersionFn = LONG(WINAPI*)(OSVERSIONINFOW*);
    OSVERSIONINFOW version{};
    version.dwOSVersionInfoSize = sizeof(version);
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    auto rtlGetVersion = ntdll != nullptr
                             ? reinterpret_cast<RtlGetVersionFn>(
                                   GetProcAddress(ntdll, "RtlGetVersion"))
                             : nullptr;
    if (rtlGetVersion != nullptr && rtlGetVersion(&version) == 0) {
        CrashLine(L"windows: %lu.%lu.%lu", version.dwMajorVersion, version.dwMinorVersion,
                  version.dwBuildNumber);
    } else {
        CrashLine(L"windows: unknown (error %lu)", GetLastError());
    }
    SYSTEM_INFO systemInfo{};
    GetNativeSystemInfo(&systemInfo);
    CrashLine(L"architecture: %u processors=%lu pageSize=%lu", systemInfo.wProcessorArchitecture,
              systemInfo.dwNumberOfProcessors, systemInfo.dwPageSize);

    EXCEPTION_RECORD* record = pointers != nullptr ? pointers->ExceptionRecord : nullptr;
    CONTEXT* context = pointers != nullptr ? pointers->ContextRecord : nullptr;
    if (record != nullptr) {
        CrashLine(L"exception: code=0x%08lX flags=0x%08lX address=%p",
                  record->ExceptionCode, record->ExceptionFlags,
                  reinterpret_cast<void*>(record->ExceptionAddress));
        if (record->ExceptionCode == 0xC0000005 && record->NumberParameters >= 2) {
            const wchar_t* operation = L"access";
            if (record->ExceptionInformation[0] == 0) {
                operation = L"read";
            } else if (record->ExceptionInformation[0] == 1) {
                operation = L"write";
            } else if (record->ExceptionInformation[0] == 8) {
                operation = L"execute";
            }
            CrashLine(L"access violation: %s at address %p", operation,
                      reinterpret_cast<void*>(record->ExceptionInformation[1]));
        }
        for (ULONG index = 0; index < record->NumberParameters && index < 15; ++index) {
            CrashLine(L"  parameter[%lu]=0x%016llX", index,
                      static_cast<unsigned long long>(record->ExceptionInformation[index]));
        }
        wchar_t moduleName[1024]{};
        DWORD64 offset = 0;
        DescribeModule(reinterpret_cast<DWORD64>(record->ExceptionAddress), moduleName,
                       std::size(moduleName), offset);
        CrashLine(L"faulting module: %s+0x%llX", moduleName[0] != L'\0' ? moduleName : L"(unknown)",
                  static_cast<unsigned long long>(offset));
    } else {
        CrashLine(L"exception: not available");
    }

#if defined(_M_X64) || defined(_M_AMD64)
    if (context != nullptr) {
        CrashLine(L"registers:");
        CrashLine(L"  RAX=%016llX RBX=%016llX RCX=%016llX",
                  static_cast<unsigned long long>(context->Rax),
                  static_cast<unsigned long long>(context->Rbx),
                  static_cast<unsigned long long>(context->Rcx));
        CrashLine(L"  RDX=%016llX RSI=%016llX RDI=%016llX",
                  static_cast<unsigned long long>(context->Rdx),
                  static_cast<unsigned long long>(context->Rsi),
                  static_cast<unsigned long long>(context->Rdi));
        CrashLine(L"  RBP=%016llX RSP=%016llX RIP=%016llX",
                  static_cast<unsigned long long>(context->Rbp),
                  static_cast<unsigned long long>(context->Rsp),
                  static_cast<unsigned long long>(context->Rip));
        CrashLine(L"  R8 =%016llX R9 =%016llX R10=%016llX",
                  static_cast<unsigned long long>(context->R8),
                  static_cast<unsigned long long>(context->R9),
                  static_cast<unsigned long long>(context->R10));
        CrashLine(L"  R11=%016llX R12=%016llX R13=%016llX",
                  static_cast<unsigned long long>(context->R11),
                  static_cast<unsigned long long>(context->R12),
                  static_cast<unsigned long long>(context->R13));
        CrashLine(L"  R14=%016llX R15=%016llX EFLAGS=%08lX",
                  static_cast<unsigned long long>(context->R14),
                  static_cast<unsigned long long>(context->R15), context->EFlags);
    }
#elif defined(_M_ARM64)
    if (context != nullptr) {
        CrashLine(L"registers:");
        for (int i = 0; i < 29; ++i) {
            CrashLine(L"  X%02d=%016llX", i, static_cast<unsigned long long>(context->X[i]));
        }
        CrashLine(L"  FP=%016llX LR=%016llX SP=%016llX PC=%016llX",
                  static_cast<unsigned long long>(context->Fp),
                  static_cast<unsigned long long>(context->Lr),
                  static_cast<unsigned long long>(context->Sp),
                  static_cast<unsigned long long>(context->Pc));
    }
#else
    if (context != nullptr) {
        CrashLine(L"registers:");
        CrashLine(L"  EAX=%08lX EBX=%08lX ECX=%08lX EDX=%08lX", context->Eax, context->Ebx,
                  context->Ecx, context->Edx);
        CrashLine(L"  ESI=%08lX EDI=%08lX EBP=%08lX ESP=%08lX EIP=%08lX", context->Esi,
                  context->Edi, context->Ebp, context->Esp, context->Eip);
    }
#endif

    if (api.valid && context != nullptr) {
        wchar_t exeDir[1024]{};
        wcsncpy_s(exeDir, std::size(exeDir), exePath, _TRUNCATE);
        if (wchar_t* const slash = wcsrchr(exeDir, L'\\')) {
            *slash = L'\0';
        }
        api.symSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS | SYMOPT_LOAD_LINES |
                          SYMOPT_FAIL_CRITICAL_ERRORS);
        const HANDLE process = GetCurrentProcess();
        if (api.symInitializeW(process, exeDir[0] != L'\0' ? exeDir : nullptr, FALSE)) {
            bool loadedAny = false;
            HANDLE snapshot = CreateToolhelp32Snapshot(
                TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, GetCurrentProcessId());
            if (snapshot != INVALID_HANDLE_VALUE) {
                MODULEENTRY32W entry{};
                entry.dwSize = sizeof(entry);
                if (Module32FirstW(snapshot, &entry)) {
                    do {
                        if (SymLoadModuleExW(process, nullptr, entry.szExePath, entry.szModule,
                                             reinterpret_cast<DWORD64>(entry.modBaseAddr),
                                             entry.modBaseSize, nullptr, 0) != 0) {
                            loadedAny = true;
                        }
                    } while (Module32NextW(snapshot, &entry));
                }
                CloseHandle(snapshot);
            }
            if (!loadedAny) {
                api.symInitializeW(process, exeDir[0] != L'\0' ? exeDir : nullptr, TRUE);
            }

            CrashLine(L"stack trace:");
            STACKFRAME64 frame{};
            frame.AddrPC.Offset = context->Rip;
            frame.AddrPC.Mode = AddrModeFlat;
            frame.AddrFrame.Offset = context->Rbp;
            frame.AddrFrame.Mode = AddrModeFlat;
            frame.AddrStack.Offset = context->Rsp;
            frame.AddrStack.Mode = AddrModeFlat;
            CONTEXT walkContext = *context;
            HANDLE thread = OpenThread(THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE,
                                       threadId);
            const bool openedThread = thread != nullptr;
            if (thread == nullptr) {
                thread = GetCurrentThread();
            }
            for (int index = 0; index < 64; ++index) {
                if (!api.stackWalk64(kMachine, process, thread, &frame, &walkContext, nullptr,
                                     api.symFunctionTableAccess64, api.symGetModuleBase64,
                                     nullptr)) {
                    break;
                }
                const DWORD64 address = frame.AddrPC.Offset;
                if (address == 0) {
                    break;
                }
                wchar_t moduleName[1024]{};
                DWORD64 offset = 0;
                DescribeModule(address, moduleName, std::size(moduleName), offset);

                alignas(8) BYTE symbolStorage[sizeof(SYMBOL_INFOW) +
                                               (MAX_SYM_NAME * sizeof(wchar_t))] = {};
                auto* const symbol = reinterpret_cast<SYMBOL_INFOW*>(symbolStorage);
                symbol->SizeOfStruct = sizeof(SYMBOL_INFOW);
                symbol->MaxNameLen = MAX_SYM_NAME;
                DWORD64 displacement = 0;
                const bool hasSymbol =
                    api.symFromAddrW(process, address, &displacement, symbol) != FALSE;
                IMAGEHLP_LINEW64 lineInfo{};
                lineInfo.SizeOfStruct = sizeof(lineInfo);
                DWORD lineDisplacement = 0;
                const bool hasLine =
                    api.symGetLineFromAddrW64 != nullptr &&
                    api.symGetLineFromAddrW64(process, address, &lineDisplacement, &lineInfo) !=
                        FALSE;
                if (hasSymbol) {
                    if (hasLine) {
                        CrashLine(L"  #%02d %s!%s+0x%llX (%s:%lu)", index,
                                  moduleName[0] != L'\0' ? moduleName : L"(unknown)", symbol->Name,
                                  static_cast<unsigned long long>(displacement), lineInfo.FileName,
                                  lineInfo.LineNumber);
                    } else {
                        CrashLine(L"  #%02d %s!%s+0x%llX", index,
                                  moduleName[0] != L'\0' ? moduleName : L"(unknown)", symbol->Name,
                                  static_cast<unsigned long long>(displacement));
                    }
                } else {
                    CrashLine(L"  #%02d %s+0x%llX", index,
                              moduleName[0] != L'\0' ? moduleName : L"(unknown)",
                              static_cast<unsigned long long>(offset));
                }
            }
            if (openedThread) {
                CloseHandle(thread);
            }
        } else {
            CrashLine(L"stack trace: dbghelp SymInitializeW failed (error %lu)", GetLastError());
        }
    } else {
        CrashLine(L"stack trace: unavailable");
    }

    CrashLine(L"modules:");
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32,
                                               GetCurrentProcessId());
    if (snapshot != INVALID_HANDLE_VALUE) {
        MODULEENTRY32W entry{};
        entry.dwSize = sizeof(entry);
        if (Module32FirstW(snapshot, &entry)) {
            do {
                CrashLine(L"  0x%016llX-0x%016llX %s",
                          static_cast<unsigned long long>(
                              reinterpret_cast<DWORD64>(entry.modBaseAddr)),
                          static_cast<unsigned long long>(
                              reinterpret_cast<DWORD64>(entry.modBaseAddr) + entry.modBaseSize),
                          entry.szExePath);
            } while (Module32NextW(snapshot, &entry));
        }
        CloseHandle(snapshot);
    }

    bool dumped = false;
    if (api.module != nullptr) {
        dumped = WriteMiniDump(api, pointers, threadId);
        CrashLine(L"minidump: %s (%s)", dumped ? L"written" : L"failed",
                  CrashDumpPathImpl().empty() ? L"(no path)" : CrashDumpPathImpl().c_str());
    } else {
        CrashLine(L"minidump: dbghelp.dll not available");
    }
    CrashLine(L"================== END CRASH ==================");
    WriteAll(Path(), true);
}

LONG WINAPI UnhandledFilter(EXCEPTION_POINTERS* pointers) {
    WriteReport(L"unhandled exception", pointers, GetCurrentThreadId());
    return EXCEPTION_EXECUTE_HANDLER;
}

LONG CALLBACK VectoredHandler(EXCEPTION_POINTERS* pointers) {
    if (pointers == nullptr || pointers->ExceptionRecord == nullptr) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    const DWORD code = pointers->ExceptionRecord->ExceptionCode;
    if (code == 0xC0000409 || code == 0xC0000602) {
        WriteReport(L"fast-fail exception", pointers, GetCurrentThreadId());
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

void InvalidParameterHandler(const wchar_t*, const wchar_t*, const wchar_t*, unsigned int,
                             uintptr_t) {
    WriteReport(L"invalid CRT parameter", nullptr, GetCurrentThreadId());
    TerminateProcess(GetCurrentProcess(), 3);
}

void PureCallHandler() {
    WriteReport(L"pure virtual function call", nullptr, GetCurrentThreadId());
    TerminateProcess(GetCurrentProcess(), 3);
}

void TerminateHandler() {
    WriteReport(L"std::terminate", nullptr, GetCurrentThreadId());
    TerminateProcess(GetCurrentProcess(), 3);
}

void AbortSignalHandler(int) {
    WriteReport(L"abort signal", nullptr, GetCurrentThreadId());
    TerminateProcess(GetCurrentProcess(), 3);
}

void Install() {
    static bool installed = false;
    if (installed) {
        return;
    }
    installed = true;
    EnsureDirectory();
    (void)Path();
    (void)CrashDumpPathImpl();
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    SetUnhandledExceptionFilter(&UnhandledFilter);
    AddVectoredExceptionHandler(1, &VectoredHandler);
    _set_invalid_parameter_handler(&InvalidParameterHandler);
    _set_purecall_handler(&PureCallHandler);
    std::set_terminate(&TerminateHandler);
    signal(SIGABRT, &AbortSignalHandler);
}

}

std::wstring Directory() {
    static const std::wstring dir = [] {
        PWSTR path = nullptr;
        std::wstring result;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_DEFAULT, nullptr,
                                            &path)) &&
            path != nullptr) {
            result = path;
            CoTaskMemFree(path);
            if (!result.empty() && result.back() != L'\\') {
                result += L'\\';
            }
            result += L"segah\\logs";
        }
        return result;
    }();
    return dir;
}

std::wstring Path() {
    static const std::wstring path = [] {
        const std::wstring dir = Directory();
        return dir.empty() ? std::wstring() : dir + L"\\segah.log";
    }();
    return path;
}

std::wstring CrashDumpPath() {
    return CrashDumpPathImpl();
}

void Error(const wchar_t* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    Message(L"ERROR", fmt, args);
    va_end(args);
}

void NotifyError(const wchar_t* fmt, ...) {
    wchar_t buffer[2048]{};
    va_list args;
    va_start(args, fmt);
    const int length = _vsnwprintf_s(buffer, std::size(buffer), _TRUNCATE, fmt, args);
    va_end(args);
    if (length < 0) {
        return;
    }
    {
        static std::mutex mutex;
        std::lock_guard<std::mutex> const lock(mutex);
        Emit(L"ERROR", buffer);
    }
    const std::wstring path = Path();
    std::wstring text(buffer);
    text += L"\r\n\r\nجزئیات این خطا در فایل لاگ ذخیره شد:\r\n";
    text += path.empty() ? L"(مسیر لاگ در دسترس نیست)" : path;
    text += L"\r\nاین فایل را می‌توانید برای عیب‌یابی در اختیار توسعه‌دهنده قرار دهید.";
    MessageBoxW(nullptr, text.c_str(), L"سه‌گاه", MB_OK | MB_ICONERROR);
}

void InstallCrashHandlers() {
    Install();
}

}
