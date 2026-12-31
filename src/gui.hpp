#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "runtime.hpp"

// -----------------------------------------------------------------------------
//  Gui — نافذة تحكم Project OW AIM ASSIST (نسخة v3.1 "Rounded Edition")
//
//  واجهة مُخصّصة بالكامل (Custom-drawn) على GDI+:
//    * نافذة بلا إطار نظام (WS_POPUP) + شريط عنوان مدمج (سحب / تصغير / إغلاق)
//    * ثيمان: JINX (بنفسجي/أزرق كهربائي/ماجنتا) · AKALI (أخضر داكن/أحمر خفيف)
//    * كل العناصر دائرية الحواف: كروت، أزرار، مفاتيح تبديل، منزلقات، قوائم
//    * حالات كاملة لكل عنصر: normal / hover / pressed / disabled + focus للبحث
//    * نفس وظائف النسخة السابقة بدون أي تغيير في منطق التصويب:
//        - AIM ON/OFF (F8) · EXIT (F7) · FOV circle (F6) · Angle mode
//        - 6 منزلقات (FOV / Smoothing / Max step / Jitter / Mouse scale / Poll rate)
//        - TARGET PRIORITY (3 أوضاع) · PROFILE لكل شخصية + بحث + تتبّع تلقائي
//        - Save now · Reload (F9) · Reset profile · حفظ تلقائي · INSERT إظهار/إخفاء
//
//  التنفيذ مخفي بالكامل في gui.cpp (PIMPL) حتى لا يتسرّب أي من رؤوس GDI+ للغير.
// -----------------------------------------------------------------------------
class Gui {
public:
    Gui();
    ~Gui();
    Gui(const Gui&) = delete;
    Gui& operator=(const Gui&) = delete;

    // تعمل حتى إغلاق النافذة (أو حتى rt->stop == true من الخيط الآخر).
    int run(Runtime* rt, HINSTANCE inst);

    static void hideConsole();

private:
    struct Impl;
    Impl* d_;
};
