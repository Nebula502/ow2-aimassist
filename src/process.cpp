#include "process.hpp"

#include <tlhelp32.h>

#include <algorithm>
#include <cwchar>
#include <string.h>

Process::~Process() {
    detach();
}

void Process::detach() {
    if (hProcess_) {
        CloseHandle(hProcess_);
        hProcess_ = nullptr;
    }
    pid_ = 0;
}

bool Process::attach(const std::wstring& exeName, std::string* err) {
    detach();

    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) {
        if (err) *err = "CreateToolhelp32Snapshot(process) failed, GetLastError=" + std::to_string(GetLastError());
        return false;
    }

    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    DWORD found = 0;

    if (Process32FirstW(snap, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, exeName.c_str()) == 0) {
                found = pe.th32ProcessID;
                break;
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);

    if (found == 0) {
        if (err) *err = "process not found: (is the game running?)";
        return false;
    }

    // Read-only access: no PROCESS_VM_WRITE, no PROCESS_VM_OPERATION
    HANDLE h = OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_INFORMATION, FALSE, found);
    if (!h) {
        if (err) *err = "OpenProcess failed, GetLastError=" + std::to_string(GetLastError());
        return false;
    }

    hProcess_ = h;
    pid_      = found;
    return true;
}

std::optional<uintptr_t> Process::moduleBase(const std::wstring& moduleName, std::string* err) const {
    if (!pid_) {
        if (err) *err = "not attached";
        return std::nullopt;
    }

    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid_);
    if (snap == INVALID_HANDLE_VALUE) {
        if (err) *err = "CreateToolhelp32Snapshot(module) failed, GetLastError=" + std::to_string(GetLastError());
        return std::nullopt;
    }

    MODULEENTRY32W me{};
    me.dwSize = sizeof(me);
    std::optional<uintptr_t> result;

    if (Module32FirstW(snap, &me)) {
        do {
            if (_wcsicmp(me.szModule, moduleName.c_str()) == 0) {
                result = reinterpret_cast<uintptr_t>(me.modBaseAddr);
                break;
            }
        } while (Module32NextW(snap, &me));
    }
    CloseHandle(snap);

    if (!result && err) *err = "module not found in target process";
    return result;
}

std::optional<size_t> Process::moduleSize(const std::wstring& moduleName) const {
    if (!pid_) return std::nullopt;

    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid_);
    if (snap == INVALID_HANDLE_VALUE) return std::nullopt;

    MODULEENTRY32W me{};
    me.dwSize = sizeof(me);
    std::optional<size_t> result;

    if (Module32FirstW(snap, &me)) {
        do {
            if (_wcsicmp(me.szModule, moduleName.c_str()) == 0) {
                result = static_cast<size_t>(me.modBaseSize);
                break;
            }
        } while (Module32NextW(snap, &me));
    }
    CloseHandle(snap);
    return result;
}

bool Process::readBytes(uintptr_t address, void* dst, size_t size) const {
    if (!hProcess_ || address < 0x10000 || size == 0 || dst == nullptr) return false;

    SIZE_T got = 0;
    if (!ReadProcessMemory(hProcess_, reinterpret_cast<LPCVOID>(address), dst, size, &got)) {
        return false;
    }
    return got == size;
}
