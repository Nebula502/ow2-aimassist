#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdint>
#include <optional>
#include <string>

// -----------------------------------------------------------------------------
//  Process — مقبض قراءة فقط على عملية اللعبة (External, read-only).
//  نستخدم PROCESS_VM_READ | PROCESS_QUERY_INFORMATION فقط، بدون
//  PROCESS_VM_WRITE / VM_OPERATION، حتى لا نملك أي قدرة على الكتابة أصلاً.
// -----------------------------------------------------------------------------
class Process {
public:
    Process() = default;
    ~Process();

    Process(const Process&) = delete;
    Process& operator=(const Process&) = delete;

    bool attach(const std::wstring& exeName, std::string* err = nullptr);
    void detach();

    bool  attached() const { return hProcess_ != nullptr; }
    DWORD pid() const { return pid_; }
    HANDLE handle() const { return hProcess_; }

    std::optional<uintptr_t> moduleBase(const std::wstring& moduleName, std::string* err = nullptr) const;
    std::optional<size_t>    moduleSize(const std::wstring& moduleName) const;

    bool readBytes(uintptr_t address, void* dst, size_t size) const;

    template <typename T>
    bool read(uintptr_t address, T& out) const {
        return readBytes(address, &out, sizeof(T));
    }

    template <typename T>
    T readOr(uintptr_t address, T fallback) const {
        T value{};
        return read<T>(address, value) ? value : fallback;
    }

private:
    HANDLE hProcess_ = nullptr;
    DWORD  pid_      = 0;
};
