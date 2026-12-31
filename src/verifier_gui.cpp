#include "verifier_gui.hpp"
#include "verifier.hpp"

#include <commctrl.h>

#include <cstdio>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace {

enum : int {
    IDC_BTN_VERIFY  = 2001,
    IDC_BTN_FIND    = 2002,
    IDC_BTN_CAP     = 2003,
    IDC_BTN_CAL     = 2004,
    IDC_BTN_HEROES  = 2005,
    IDC_BTN_SNAP    = 2006,
    IDC_BTN_DIFF    = 2007,
    IDC_BTN_GEN     = 2008,
    IDC_BTN_AUTO    = 2009,
    IDC_EDIT_OUT    = 2100,
    IDC_LBL_STATUS  = 2101,
};

const COLORREF kBg      = RGB(10, 16, 28);
const COLORREF kPanel   = RGB(14, 21, 35);
const COLORREF kBorder  = RGB(32, 48, 72);
const COLORREF kText    = RGB(226, 232, 240);
const COLORREF kMuted   = RGB(122, 142, 170);
const COLORREF kAccent  = RGB(34, 211, 238);
const COLORREF kAccentD = RGB(9, 90, 110);
const COLORREF kGreen   = RGB(74, 222, 128);
const COLORREF kRed     = RGB(248, 113, 113);
const COLORREF kAmber   = RGB(251, 191, 36);

const int kW = 880, kH = 640;
const UINT WM_CMD_DONE = WM_APP + 1;

HWND  g_hwnd = nullptr;
HWND  g_edit = nullptr;
HWND  g_status = nullptr;
HFONT g_font = nullptr, g_fontBold = nullptr, g_fontSmall = nullptr, g_fontTitle = nullptr, g_fontMono = nullptr;
HBRUSH g_bg = nullptr, g_panel = nullptr;

std::thread g_worker;
std::mutex  g_resMtx;
std::string g_resText;
int         g_resCode = 0;
bool        g_busy = false;
bool        g_lastOk = true;
bool        g_ran = false;
int         g_autoMode = 0;   // 0 = off | 1 = find (only report) | 2 = auto (write offsets.hpp -> rebuild) | 3 = auto + verify

std::wstring toWide(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    if (n <= 0) return {};
    std::wstring w(static_cast<size_t>(n - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, w.data(), n);
    return w;
}

// EDIT control expects \r\n line endings
std::wstring toWideCrlf(const std::string& s) {
    const std::wstring w = toWide(s);
    std::wstring r;
    r.reserve(w.size() + w.size() / 16 + 8);
    for (const wchar_t ch : w) {
        if (ch == L'\n') r += L"\r\n";
        else             r += ch;
    }
    return r;
}

void startCommand(HWND hwnd, const wchar_t* cmd) {
    if (g_busy) return;
    if (g_worker.joinable()) g_worker.join();

    g_busy = true;
    g_ran = true;
    SetWindowTextW(g_status, L"Running ...");
    SetWindowTextW(g_edit, L"");
    InvalidateRect(hwnd, nullptr, TRUE);

    std::vector<std::wstring> args;
    args.push_back(L"ow2_offsets");
    args.push_back(cmd);
    if (std::wstring(cmd) == L"--snapshot" || std::wstring(cmd) == L"--diff") args.push_back(L"before");

    g_worker = std::thread([hwnd, args]() {
        std::vector<wchar_t*> argv;
        argv.reserve(args.size());
        for (auto& s : args) argv.push_back(const_cast<wchar_t*>(s.c_str()));
        verifierBeginCapture();
        const int rc = runOffsetsCli(static_cast<int>(argv.size()), argv.data());
        std::string out = verifierEndCapture();
        {
            std::lock_guard<std::mutex> lk(g_resMtx);
            g_resText = out;
            g_resCode = rc;
        }
        PostMessageW(hwnd, WM_CMD_DONE, static_cast<WPARAM>(rc), 0);
    });
}

void launchUpdateBat() {
    wchar_t exePath[MAX_PATH] = L"";
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    std::wstring p(exePath);
    const size_t pos = p.find_last_of(L"\\/");
    if (pos == std::wstring::npos) return;
    p = p.substr(0, pos + 1) + L"update.bat";

    std::wstring cmd = L"cmd.exe /c \"\"" + p + L"\"\"";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NEW_CONSOLE, nullptr, nullptr, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
}

void startAutoUpdate(HWND hwnd) {
    if (g_busy) return;
    if (g_worker.joinable()) g_worker.join();
    g_busy = true;
    g_ran = true;
    SetWindowTextW(g_status, L"AUTO UPDATE: scanning signatures ...");
    SetWindowTextW(g_edit, L"");
    InvalidateRect(hwnd, nullptr, TRUE);

    g_worker = std::thread([hwnd]() {
        std::vector<std::wstring> args;
        args.push_back(L"ow2_offsets");
        args.push_back(L"--autoupdate");
        std::vector<wchar_t*> argv;
        for (auto& s : args) argv.push_back(const_cast<wchar_t*>(s.c_str()));
        verifierBeginCapture();
        const int rc = runOffsetsCli(static_cast<int>(argv.size()), argv.data());
        std::string out = verifierEndCapture();
        int mode = 3;
        if (rc == 0) mode = (out.find("[UPDATE]") != std::string::npos) ? 2 : 1;
        {
            std::lock_guard<std::mutex> lk(g_resMtx);
            g_resText = out;
            g_resCode = rc;
            g_autoMode = mode;
        }
        PostMessageW(hwnd, WM_CMD_DONE, static_cast<WPARAM>(rc), 1);
    });
}

void drawButton(const DRAWITEMSTRUCT* di) {
    wchar_t text[96] = L"";
    GetWindowTextW(di->hwndItem, text, 96);
    const int id = di->CtlID;
    const bool pressed = (di->itemState & ODS_SELECTED) != 0;

    COLORREF fill = pressed ? RGB(26, 36, 56) : kPanel;
    COLORREF border = kBorder;
    COLORREF txt = kText;

    if (id == IDC_BTN_VERIFY) {
        fill = pressed ? RGB(8, 120, 140) : kAccentD;
        border = kAccent;
        txt = kText;
    }
    if (g_busy) { fill = RGB(18, 24, 36); txt = kMuted; border = kBorder; }

    HBRUSH b = CreateSolidBrush(fill);
    HPEN   pen = CreatePen(PS_SOLID, 1, border);
    HBRUSH ob = reinterpret_cast<HBRUSH>(SelectObject(di->hDC, b));
    HPEN   op = reinterpret_cast<HPEN>(SelectObject(di->hDC, pen));
    RoundRect(di->hDC, di->rcItem.left, di->rcItem.top, di->rcItem.right, di->rcItem.bottom, 10, 10);
    SelectObject(di->hDC, ob);
    SelectObject(di->hDC, op);
    DeleteObject(b);
    DeleteObject(pen);

    SetBkMode(di->hDC, TRANSPARENT);
    SetTextColor(di->hDC, txt);
    RECT tr = di->rcItem;
    HFONT of = reinterpret_cast<HFONT>(SelectObject(di->hDC, id == IDC_BTN_VERIFY ? g_fontBold : g_font));
    DrawTextW(di->hDC, text, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(di->hDC, of);
}

void paintBackdrop(HDC hdc) {
    RECT rc{};
    GetClientRect(g_hwnd, &rc);
    HBRUSH b = CreateSolidBrush(kBg);
    FillRect(hdc, &rc, b);
    DeleteObject(b);

    RECT top{ 0, 0, rc.right, 3 };
    HBRUSH ab = CreateSolidBrush(kAccent);
    FillRect(hdc, &top, ab);
    DeleteObject(ab);

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, kAccent);
    HFONT of = reinterpret_cast<HFONT>(SelectObject(hdc, g_fontTitle));
    RECT tr{ 20, 8, 600, 44 };
    DrawTextW(hdc, L"OW2 OFFSETS — VERIFIER", -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    SelectObject(hdc, g_fontSmall);
    SetTextColor(hdc, kMuted);
    RECT sr{ 22, 44, 860, 62 };
    DrawTextW(hdc, L"Overwatch 2 · build 2.26.0.1.156318 · ReadProcessMemory only · report → offsets_report.txt", -1, &sr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    RECT sr2{ 640, 44, 860, 62 };
    DrawTextW(hdc, L"F5 = verify", -1, &sr2, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    SelectObject(hdc, of);
}

void buildControls(HWND hwnd, HINSTANCE inst) {
    g_font      = CreateFontW(-15, 0, 0, 0, FW_NORMAL,   FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    g_fontBold  = CreateFontW(-15, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    g_fontSmall = CreateFontW(-12, 0, 0, 0, FW_NORMAL,   FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    g_fontTitle = CreateFontW(-26, 0, 0, 0, FW_BOLD,     FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    g_fontMono  = CreateFontW(-14, 0, 0, 0, FW_NORMAL,   FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");
    g_bg    = CreateSolidBrush(kBg);
    g_panel = CreateSolidBrush(kPanel);

    auto mkButton = [&](const wchar_t* text, int id, int x, int y, int w, int h) {
        HWND c = CreateWindowExW(0, L"BUTTON", text, WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                                 x, y, w, h, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), inst, nullptr);
        SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(g_font), TRUE);
        return c;
    };

    // action buttons
    mkButton(L"▶  RUN VERIFY  (F5)", IDC_BTN_VERIFY, 20,  74, 250, 42);
    mkButton(L"Find Offsets",      IDC_BTN_FIND,   280, 74, 150, 42);
    mkButton(L"Scan Capacity",     IDC_BTN_CAP,    438, 74, 150, 42);
    mkButton(L"Calibrate",         IDC_BTN_CAL,    596, 74, 130, 42);
    mkButton(L"AUTO UPDATE",       IDC_BTN_AUTO,   734, 74, 126, 42);

    // second row
    mkButton(L"Dump Heroes",       IDC_BTN_HEROES, 20,  126, 200, 34);
    mkButton(L"Snapshot (before)", IDC_BTN_SNAP,   232, 126, 200, 34);
    mkButton(L"Diff (before)",     IDC_BTN_DIFF,   444, 126, 200, 34);
    mkButton(L"Gen Signatures",    IDC_BTN_GEN,    656, 126, 204, 34);

    g_edit = CreateWindowExW(0, L"EDIT", L"",
                             WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
                             20, 172, 840, 400, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_EDIT_OUT)), inst, nullptr);
    SendMessageW(g_edit, WM_SETFONT, reinterpret_cast<WPARAM>(g_fontMono), TRUE);

    g_status = CreateWindowExW(0, L"STATIC", L"Press RUN VERIFY (F5) — the game must be running.",
                               WS_CHILD | WS_VISIBLE | SS_LEFT,
                               20, 584, 840, 20, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_LBL_STATUS)), inst, nullptr);
    SendMessageW(g_status, WM_SETFONT, reinterpret_cast<WPARAM>(g_fontSmall), TRUE);

    HWND hint = CreateWindowExW(0, L"STATIC", L"CLI: ow2_offsets.exe --verify | --find-offsets | --scan-capacity | --calibrate | --dump-heroes | --snapshot <lbl> | --diff <lbl> | --gen-signatures",
                                WS_CHILD | WS_VISIBLE | SS_LEFT,
                                20, 606, 840, 18, hwnd, nullptr, inst, nullptr);
    SendMessageW(hint, WM_SETFONT, reinterpret_cast<WPARAM>(g_fontSmall), TRUE);
}

LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE:
        g_hwnd = hwnd;
        buildControls(hwnd, reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(hwnd, GWLP_HINSTANCE)));
        return 0;

    case WM_ERASEBKGND: {
        HDC hdc = reinterpret_cast<HDC>(wp);
        RECT rc{};
        GetClientRect(hwnd, &rc);
        FillRect(hdc, &rc, g_bg);
        return 1;
    }

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        paintBackdrop(hdc);
        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_CTLCOLORSTATIC: {
        HDC hdc = reinterpret_cast<HDC>(wp);
        HWND h = reinterpret_cast<HWND>(lp);
        if (h == g_edit) {
            SetTextColor(hdc, kText);
            SetBkColor(hdc, kPanel);
            return reinterpret_cast<LRESULT>(g_panel);
        }
        if (h == g_status) {
            SetTextColor(hdc, !g_ran ? kMuted : (g_lastOk ? kGreen : kRed));
            SetBkColor(hdc, kBg);
            SetBkMode(hdc, TRANSPARENT);
            return reinterpret_cast<LRESULT>(g_bg);
        }
        SetTextColor(hdc, kMuted);
        SetBkColor(hdc, kBg);
        SetBkMode(hdc, TRANSPARENT);
        return reinterpret_cast<LRESULT>(g_bg);
    }

    case WM_DRAWITEM: {
        drawButton(reinterpret_cast<const DRAWITEMSTRUCT*>(lp));
        return TRUE;
    }

    case WM_COMMAND: {
        const int id = LOWORD(wp);
        const int code = HIWORD(wp);
        if (code != BN_CLICKED) return 0;
        switch (id) {
        case IDC_BTN_VERIFY: startCommand(hwnd, L"--verify"); break;
        case IDC_BTN_FIND:   startCommand(hwnd, L"--find-offsets"); break;
        case IDC_BTN_CAP:    startCommand(hwnd, L"--scan-capacity"); break;
        case IDC_BTN_CAL:    startCommand(hwnd, L"--calibrate"); break;
        case IDC_BTN_HEROES: startCommand(hwnd, L"--dump-heroes"); break;
        case IDC_BTN_SNAP:   startCommand(hwnd, L"--snapshot"); break;
        case IDC_BTN_DIFF:   startCommand(hwnd, L"--diff"); break;
        case IDC_BTN_GEN:    startCommand(hwnd, L"--gen-signatures"); break;
        case IDC_BTN_AUTO:   startAutoUpdate(hwnd); break;
        default: break;
        }
        return 0;
    }

    case WM_KEYDOWN:
        if (wp == VK_F5) startCommand(hwnd, L"--verify");
        return 0;

    case WM_CMD_DONE: {
        if (g_worker.joinable()) g_worker.join();
        std::string out;
        {
            std::lock_guard<std::mutex> lk(g_resMtx);
            out.swap(g_resText);
        }
        g_busy = false;
        g_ran = true;

        if (lp == 1) { // AUTO UPDATE
            const int mode = g_autoMode;
            g_autoMode = 0;
            if (mode == 2) {
                out += "\r\n>>> offsets.hpp updated — launching update.bat (rebuild + verify)...\r\n>>> this window will close; watch the new console window.\r\n";
                SetWindowTextW(g_edit, toWideCrlf(out).c_str());
                SetWindowTextW(g_status, L"AUTO UPDATE: offsets.hpp patched — rebuilding via update.bat ...");
                g_lastOk = true;
                InvalidateRect(hwnd, nullptr, TRUE);
                UpdateWindow(hwnd);
                launchUpdateBat();
                PostMessageW(hwnd, WM_CLOSE, 0, 0);
                return 0;
            }
            g_lastOk = (mode == 1);
            SetWindowTextW(g_edit, toWideCrlf(out).c_str());
            SendMessageW(g_edit, EM_SETSEL, 0, 0);
            SetWindowTextW(g_status, mode == 1 ? L"AUTO UPDATE: nothing to change — all statics match offsets.hpp"
                                               : L"AUTO UPDATE: FAILED — offsets.hpp not modified (see output)");
            InvalidateRect(hwnd, nullptr, TRUE);
            return 0;
        }

        SetWindowTextW(g_edit, toWideCrlf(out).c_str());
        SendMessageW(g_edit, EM_SETSEL, 0, 0);
        g_lastOk = (wp == 0);
        SetWindowTextW(g_status, g_lastOk ? L"RESULT: OK  (exit 0)" : L"RESULT: FAIL / SUSPECT  (exit != 0) — see output above");
        InvalidateRect(hwnd, nullptr, TRUE);
        return 0;
    }

    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;

    case WM_DESTROY:
        if (g_worker.joinable()) g_worker.join();
        if (g_font)      { DeleteObject(g_font);      g_font = nullptr; }
        if (g_fontBold)  { DeleteObject(g_fontBold);  g_fontBold = nullptr; }
        if (g_fontSmall) { DeleteObject(g_fontSmall); g_fontSmall = nullptr; }
        if (g_fontTitle) { DeleteObject(g_fontTitle); g_fontTitle = nullptr; }
        if (g_fontMono)  { DeleteObject(g_fontMono);  g_fontMono = nullptr; }
        if (g_bg)        { DeleteObject(g_bg);        g_bg = nullptr; }
        if (g_panel)     { DeleteObject(g_panel);     g_panel = nullptr; }
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

int runVerifierGui(HINSTANCE inst) {
    InitCommonControls();

    WNDCLASSEXW wc{};
    wc.cbSize        = sizeof(wc);
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = wndProc;
    wc.hInstance     = inst;
    wc.hCursor       = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = L"OW2OffsetsGuiWnd";
    RegisterClassExW(&wc);

    RECT rc{ 0, 0, kW, kH };
    AdjustWindowRect(&rc, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN, FALSE);

    HWND hwnd = CreateWindowExW(0, L"OW2OffsetsGuiWnd", L"OW2 OFFSETS — VERIFIER",
                                WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN,
                                CW_USEDEFAULT, CW_USEDEFAULT, rc.right - rc.left, rc.bottom - rc.top,
                                nullptr, nullptr, inst, nullptr);
    if (!hwnd) return 1;
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
