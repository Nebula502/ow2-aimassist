#include "watchdog.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dbghelp.h>

#include <cstdio>

namespace {

void dumpThread(DWORD tid, FILE* f) {
    if (!tid) { std::fprintf(f, "  (tid=0)\n"); return; }
    HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, tid);
    if (!h) { std::fprintf(f, "  (cannot open thread %lu err=%lu)\n", tid, GetLastError()); return; }

    SuspendThread(h);
    CONTEXT ctx{};
    ctx.ContextFlags = CONTEXT_FULL;
    if (GetThreadContext(h, &ctx)) {
        STACKFRAME64 sf{};
        sf.AddrPC.Offset    = ctx.Rip; sf.AddrPC.Mode    = AddrModeFlat;
        sf.AddrFrame.Offset = ctx.Rbp; sf.AddrFrame.Mode = AddrModeFlat;
        sf.AddrStack.Offset = ctx.Rsp; sf.AddrStack.Mode = AddrModeFlat;

        HANDLE hp = GetCurrentProcess();
        for (int i = 0; i < 48; ++i) {
            if (!StackWalk64(IMAGE_FILE_MACHINE_AMD64, hp, h, &sf, &ctx,
                             nullptr, SymFunctionTableAccess64, SymGetModuleBase64, nullptr)) break;
            if (!sf.AddrPC.Offset) break;

            char buf[sizeof(SYMBOL_INFO) + 256] = {};
            auto* si = reinterpret_cast<SYMBOL_INFO*>(buf);
            si->SizeOfStruct = sizeof(SYMBOL_INFO);
            si->MaxNameLen   = 255;
            DWORD64 disp = 0;
            if (SymFromAddr(hp, sf.AddrPC.Offset, &disp, si)) {
                std::fprintf(f, "  #%02d %s+0x%llX\n", i, si->Name, static_cast<unsigned long long>(disp));
            } else {
                IMAGEHLP_MODULE64 mi{};
                mi.SizeOfStruct = sizeof(mi);
                if (SymGetModuleInfo64(hp, sf.AddrPC.Offset, &mi)) {
                    std::fprintf(f, "  #%02d %s+0x%llX\n", i, mi.ModuleName,
                                 static_cast<unsigned long long>(sf.AddrPC.Offset - mi.BaseOfImage));
                } else {
                    std::fprintf(f, "  #%02d 0x%llX\n", i, static_cast<unsigned long long>(sf.AddrPC.Offset));
                }
            }
        }
    } else {
        std::fprintf(f, "  (GetThreadContext failed err=%lu)\n", GetLastError());
    }
    ResumeThread(h);
    CloseHandle(h);
}

} // namespace

void watchdogMain(Runtime* rt) {
    FILE* f = std::fopen("watchdog.log", "a");
    if (!f) return;

    SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS | SYMOPT_LOAD_LINES);
    SymInitialize(GetCurrentProcess(), nullptr, TRUE);

    unsigned int lastGui = 0, lastLoop = 0;
    ULONGLONG lastGuiChange  = GetTickCount64();
    ULONGLONG lastLoopChange = GetTickCount64();
    int dumped = 0;

    for (;;) {
        Sleep(500);
        if (rt->stop.load()) break;

        const unsigned int g = rt->guiTick.load();
        const unsigned int l = rt->loopTick.load();
        const ULONGLONG now = GetTickCount64();

        if (g != lastGui)   { lastGui = g;   lastGuiChange  = now; }
        if (l != lastLoop)  { lastLoop = l;  lastLoopChange = now; }

        const bool guiStall  = (now - lastGuiChange)  > 3000;
        const bool loopStall = (now - lastLoopChange) > 3000;

        if ((guiStall || loopStall) && dumped < 8) {
            ++dumped;
            std::fprintf(f, "[%llu] STALL gui=%d (%.1fs) loop=%d (%.1fs) ticks g=%u l=%u\n",
                         static_cast<unsigned long long>(now), guiStall ? 1 : 0,
                         (now - lastGuiChange) / 1000.0, loopStall ? 1 : 0,
                         (now - lastLoopChange) / 1000.0, g, l);
            std::fflush(f);
            if (guiStall)  dumpThread(rt->guiTid.load(), f);
            if (loopStall) dumpThread(rt->loopTid.load(), f);
            std::fflush(f);
        }
    }

    SymCleanup(GetCurrentProcess());
    std::fclose(f);
}
