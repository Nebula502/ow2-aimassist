#pragma once
#include <memory>
#include <string>

// -----------------------------------------------------------------------------
//  InputBackend - moves the mouse by a relative (dx, dy) delta in "mouse counts".
//
//  SendInputBackend : default. Uses SendInput with MOUSEEVENTF_MOVE.
//                     (not mouse_event - the newer API.)
//  ArduinoBackend   : optional (build with -DOW2_ENABLE_ARDUINO=ON). Sends the
//                     deltas over a COM port to an Arduino board that acts as a
//                     HID mouse. The input then appears to come from a separate
//                     USB device, not from the OS input stack.
// -----------------------------------------------------------------------------
class InputBackend {
public:
    virtual ~InputBackend() = default;
    virtual bool moveRelative(int dx, int dy) = 0;
    virtual const char* name() const = 0;
};

class SendInputBackend final : public InputBackend {
public:
    bool moveRelative(int dx, int dy) override;
    const char* name() const override { return "SendInput"; }
};

#ifdef OW2_ENABLE_ARDUINO
class ArduinoBackend final : public InputBackend {
public:
    ~ArduinoBackend() override;
    bool open(const std::string& port, unsigned baud);
    void close();
    bool moveRelative(int dx, int dy) override;
    const char* name() const override { return "ArduinoHID"; }
private:
    void* handle_ = nullptr; // HANDLE (kept as void* so windows.h is not pulled in here)
};
#endif
