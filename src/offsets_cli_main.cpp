// =============================================================================
//  offsets_cli_main.cpp - ow2_offsets.exe (offset verifier/updater tool)
//  Entry point:
//    no arguments  -> GUI window (default when double-clicked)
//    with arguments-> CLI mode:
//      --verify          run all checks + offsets_report.txt + offsets_snippet.hpp
//      --find-offsets    scan the signatures.ini patterns and re-resolve statics
//      --scan-capacity   test ENTITY_CAPACITY around ENTITY_LIST
//      --calibrate       calibrate component fields: hp / team / uid
//      --dump-heroes     print the hero table + hero ids read from memory
//      --snapshot <lbl>  save a memory snapshot (snapshot_<lbl>.txt)
//      --diff <lbl>      compare the current read against snapshot_<lbl>.txt
//      --gen-signatures  regenerate signatures.ini from the current build
// =============================================================================

#include <windows.h>

#include <cstdio>
#include <string>

#include "verifier.hpp"
#include "verifier_gui.hpp"

int wmain(int argc, wchar_t** argv) {
    SetConsoleOutputCP(CP_UTF8);

    // No arguments (or --gui) -> GUI window
    if (argc <= 1 || (argc == 2 && _wcsicmp(argv[1], L"--gui") == 0)) {
        FreeConsole();
        return runVerifierGui(GetModuleHandleW(nullptr));
    }

    const int rc = runOffsetsCli(argc, argv);
    if (rc < 0) {
        std::printf("usage: ow2_offsets <command>\n"
                    "  (no args)  -> GUI\n"
                    "  --verify | --find-offsets | --scan-capacity | --calibrate | --dump-heroes |\n"
                    "  --snapshot <label> | --diff <label> | --gen-signatures\n");
        return 2;
    }
    return rc;
}
