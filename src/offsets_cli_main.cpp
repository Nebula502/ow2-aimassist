// =============================================================================
//  offsets_cli_main.cpp — ow2_offsets.exe (أداة فحص/تحديث الأوفستات)
//  بدون وسائط  → واجهة GUI (ثيم داكن)
//  مع وسائط    → CLI فقط:
//    --verify          فحوصات شاملة + offsets_report.txt + offsets_snippet.hpp
//    --find-offsets    فحص تواقيع signatures.ini وطباعة كل المطابقات
//    --scan-capacity   البحث عن مرشحي ENTITY_CAPACITY حول ENTITY_LIST
//    --calibrate       نطاق إزاحات صغير لـ hp / team / uid
//    --dump-heroes     جدول الشخصيات + هوية الشخصيات الحالية في الذاكرة
//    --snapshot <lbl>  حفظ لقطة حالة (snapshot_<lbl>.txt)
//    --diff <lbl>      مقارنة اللقطة الحالية مع snapshot_<lbl>.txt
//    --gen-signatures  توليد signatures.ini من البناء الحالي
// =============================================================================

#include <windows.h>

#include <cstdio>
#include <string>

#include "verifier.hpp"
#include "verifier_gui.hpp"

int wmain(int argc, wchar_t** argv) {
    SetConsoleOutputCP(CP_UTF8);

    // بدون أوامر (أو --gui) → واجهة GUI
    if (argc <= 1 || (argc == 2 && _wcsicmp(argv[1], L"--gui") == 0)) {
        FreeConsole();
        return runVerifierGui(GetModuleHandleW(nullptr));
    }

    const int rc = runOffsetsCli(argc, argv);
    if (rc < 0) {
        std::printf("usage: ow2_offsets <command>\n"
                    "  (no args)  → GUI\n"
                    "  --verify | --find-offsets | --scan-capacity | --calibrate | --dump-heroes |\n"
                    "  --snapshot <label> | --diff <label> | --gen-signatures\n");
        return 2;
    }
    return rc;
}
