#pragma once
#include <memory>
#include <string>

// -----------------------------------------------------------------------------
//  InputBackend — واجهة إدخال نسبي (dx, dy) بوحدات "عدّاد الماوس".
//
//  SendInputBackend : الافتراضي. يستخدم SendInput مع MOUSEEVENTF_MOVE النسبي.
//                     (ليس mouse_event — الأخير مهجور.)
//  ArduinoBackend   : اختياري (يُبنى مع -DOW2_ENABLE_ARDUINO=ON). يرسل الحركة
//                     عبر منفذ COM إلى لوحة Arduino تعمل كـ HID ماوس حقيقي.
//                     هذا يخفي الحركة عن عملية اللعبة كلياً (input يأتي من جهاز
//                     USB مختلف) — أعلى درجة تقليل كشف في جانب الإدخال.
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
    void* handle_ = nullptr; // HANDLE (نُبقيه void* لتجنب windows.h في الهيدر)
};
#endif
