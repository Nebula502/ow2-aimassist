#include "input.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdio>

bool SendInputBackend::moveRelative(int dx, int dy) {
    if (dx == 0 && dy == 0) return true;

    INPUT in{};
    in.type           = INPUT_MOUSE;
    in.mi.dx          = dx;
    in.mi.dy          = dy;
    in.mi.dwFlags     = MOUSEEVENTF_MOVE; // relative move
    in.mi.time        = 0;
    in.mi.dwExtraInfo = 0;

    return SendInput(1, &in, sizeof(INPUT)) == 1;
}

#ifdef OW2_ENABLE_ARDUINO

ArduinoBackend::~ArduinoBackend() {
    close();
}

bool ArduinoBackend::open(const std::string& port, unsigned baud) {
    close();

    std::string full = "\\\\.\\" + port;
    HANDLE h = CreateFileA(full.c_str(),
                           GENERIC_READ | GENERIC_WRITE,
                           0, nullptr, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;

    DCB dcb{};
    dcb.DCBlength = sizeof(dcb);
    if (!GetCommState(h, &dcb)) {
        CloseHandle(h);
        return false;
    }
    dcb.BaudRate = baud;
    dcb.ByteSize = 8;
    dcb.Parity   = NOPARITY;
    dcb.StopBits = ONESTOPBIT;
    if (!SetCommState(h, &dcb)) {
        CloseHandle(h);
        return false;
    }

    COMMTIMEOUTS to{};
    to.WriteTotalTimeoutConstant = 5;
    SetCommTimeouts(h, &to);

    handle_ = reinterpret_cast<void*>(h);
    return true;
}

void ArduinoBackend::close() {
    if (handle_) {
        CloseHandle(reinterpret_cast<HANDLE>(handle_));
        handle_ = nullptr;
    }
}

bool ArduinoBackend::moveRelative(int dx, int dy) {
    if (!handle_) return false;
    if (dx == 0 && dy == 0) return true;

    // Protocol: "M <dx> <dy>\n" - same as the sketch in the README.
    char buf[64];
    const int len = snprintf(buf, sizeof(buf), "M %d %d\n", dx, dy);
    if (len <= 0) return false;

    DWORD written = 0;
    HANDLE h = reinterpret_cast<HANDLE>(handle_);
    return WriteFile(h, buf, static_cast<DWORD>(len), &written, nullptr) &&
           written == static_cast<DWORD>(len);
}

#endif // OW2_ENABLE_ARDUINO
