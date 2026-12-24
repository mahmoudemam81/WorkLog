#include "ui.h"

using namespace Gdiplus;

namespace ui {

namespace {

struct DropState {
    vector<wstring> items;
    int cur;
    int hover;
    int rowH;
    HWND hwnd;
    std::function<void(int)> cb;
    DropState() : cur(-1), hover(-1), rowH(30), hwnd(nullptr) {}
};

DropState g_drop;
bool g_dropClassReady = false;

void DropPaint(HWND hwnd) {
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(hwnd, &ps);
    RECT rc;
    GetClientRect(hwnd, &rc);
    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
    HGDIOBJ old = SelectObject(mem, bmp);
    {
        Graphics g(mem);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        FillRect(g, Rect(0, 0, rc.right, rc.bottom), kCard);
        for (int i = 0; i < (int)g_drop.items.size(); i++) {
            Rect r(0, i * g_drop.rowH, rc.right, g_drop.rowH);
            if (i == g_drop.hover) FillRect(g, r, kSel);
            else if (i == g_drop.cur) FillRect(g, r, kHover);
            DrawStr(g, g_drop.items[i], Rect(r.x + S(10), r.y, r.w - S(20), r.h), A().fBody,
                    kText, AL_RIGHT);
        }
    }
    BitBlt(hdc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
    EndPaint(hwnd, &ps);
}

LRESULT CALLBACK DropProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_PAINT: DropPaint(hwnd); return 0;
    case WM_MOUSEMOVE: {
        int y = GET_Y_LPARAM(lp);
        int idx = y / g_drop.rowH;
        if (idx != g_drop.hover) { g_drop.hover = idx; InvalidateRect(hwnd, nullptr, FALSE); }
        return 0;
    }
    case WM_LBUTTONDOWN: {
        int y = GET_Y_LPARAM(lp);
        int x = GET_X_LPARAM(lp);
        RECT rc;
        GetClientRect(hwnd, &rc);
        int idx = y / g_drop.rowH;
        if (x < 0 || y < 0 || x >= rc.right || y >= rc.bottom) idx = -1;
        if (idx >= 0 && idx < (int)g_drop.items.size()) {
            std::function<void(int)> cb = g_drop.cb;
            g_drop.cb = nullptr;
            DestroyWindow(hwnd);
            if (cb) cb(idx);
        } else {
            // the click was outside the list: close it and let the window
            // underneath act on the same click (before, it was swallowed and the
            // user had to click twice on tabs and buttons)
            POINT pt;
            pt.x = GET_X_LPARAM(lp);
            pt.y = GET_Y_LPARAM(lp);
            ClientToScreen(hwnd, &pt);
            DestroyWindow(hwnd);
            HWND main = A().hwnd;
            if (main) {
                POINT c2 = pt;
                ScreenToClient(main, &c2);
                PostMessageW(main, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(c2.x, c2.y));
                PostMessageW(main, WM_LBUTTONUP, 0, MAKELPARAM(c2.x, c2.y));
            }
        }
        return 0;
    }
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) DestroyWindow(hwnd);
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE) DestroyWindow(hwnd);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace

void ShowDropdown(const Rect& anchor, const vector<wstring>& items, int current,
                  std::function<void(int)> cb) {
    if (items.empty()) return;
    App& a = A();
    if (a.testMode) { if (cb) cb(a.testDropdownIndex); return; }
    if (!g_dropClassReady) {
        WNDCLASSEXW wc;
        ZeroMemory(&wc, sizeof(wc));
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = DropProc;
        wc.hInstance = a.inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = L"AttendanceDrop";
        RegisterClassExW(&wc);
        g_dropClassReady = true;
    }
    g_drop.items = items;
    g_drop.cur = current;
    g_drop.hover = -1;
    g_drop.rowH = S(32);
    g_drop.cb = cb;

    POINT pt;
    GetCursorPos(&pt);
    int clientW = anchor.w > 0 ? anchor.w : S(220);
    int clientH = (int)items.size() * g_drop.rowH + S(2);
    int w = 0, h = 0;
    DialogSizeForClient(WS_POPUP | WS_BORDER, WS_EX_TOPMOST | WS_EX_TOOLWINDOW, clientW, clientH, w, h);
    int x = pt.x - w;
    int y = pt.y;
    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    if (x < wa.left) x = wa.left;
    if (y + h > wa.bottom) y = pt.y - h;
    if (y < wa.top) y = wa.top;
    HWND pop = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"AttendanceDrop", L"",
                               WS_POPUP | WS_BORDER, x, y, w, h, a.hwnd, nullptr, a.inst, nullptr);
    if (!pop) return;
    g_drop.hwnd = pop;
    ShowWindow(pop, SW_SHOWNA);
    SetForegroundWindow(pop);
    SetCapture(pop);
    InvalidateRect(pop, nullptr, FALSE);
    MSG msg;
    while (IsWindow(pop) && GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    ReleaseCapture();
    g_drop.hwnd = nullptr;
}

// Same list, but the caller works with its own key list: it maps the returned index.
void ShowDropdownKeys(const Rect& anchor, const vector<wstring>& items, const vector<wstring>& keys,
                      const wstring& currentKey, std::function<void(int)> cb) {
    (void)keys;
    (void)currentKey;
    ShowDropdown(anchor, items, -1, cb);
}

// ---------------- form dialog ----------------
namespace {

struct FormState {
    vector<FormField>* fields;
    Rect okRect, cancelRect;
    HWND hwnd;
    int hoverBtn;
    bool done;
    bool ok;
    FormState() : fields(nullptr), hwnd(nullptr), hoverBtn(0), done(false), ok(false) {}
};

FormState g_form;
bool g_formClassReady = false;

int FormFieldH() { return S(66); }

// CreateWindowExW takes the size of the whole window, caption and border included,
// while every layout below works in client coordinates. Before, the client size was
// handed to CreateWindowExW directly, so every dialog came out ~35px short: the last
// field was covered by the buttons. This converts one into the other.
static void SizeForClientImpl(DWORD style, DWORD exStyle, int clientW, int clientH, int& winW, int& winH) {
    RECT r;
    r.left = 0; r.top = 0; r.right = clientW; r.bottom = clientH;
    AdjustWindowRectEx(&r, style, FALSE, exStyle);
    winW = r.right - r.left;
    winH = r.bottom - r.top;
}

// The whole dialog layout as arithmetic, so the buttons can never land on the last
// field again (and a test can check it without opening a window).
static void FormRectsImpl(int fieldCount, int clientW, int clientH, vector<Rect>& boxes,
                          Rect& okRect, Rect& cancelRect) {
    boxes.clear();
    int pad = S(22);
    int y = S(20);
    for (int i = 0; i < fieldCount; i++) {
        boxes.push_back(Rect(pad, y + S(22), clientW - pad * 2, S(34)));
        y += FormFieldH();
    }
    int by = clientH - S(60);
    okRect = Rect(pad, by, (clientW - pad * 2 - S(12)) / 2, S(38));
    cancelRect = Rect(pad + okRect.w + S(12), by, okRect.w, S(38));
}

void FormLayout(HWND hwnd) {
    RECT rc;
    GetClientRect(hwnd, &rc);
    int pad = S(22);
    int y = S(20);
    vector<Rect> boxes;
    Rect okR, cancelR;
    FormRectsImpl((int)g_form.fields->size(), rc.right, rc.bottom, boxes, okR, cancelR);
    for (size_t i = 0; i < g_form.fields->size(); i++) {
        FormField& f = (*g_form.fields)[i];
        f.labelRect = Rect(pad, y, rc.right - pad * 2, S(20));
        if (i < boxes.size()) f.boxRect = boxes[i];
        if (f.hwnd) MoveWindow(f.hwnd, f.boxRect.x + S(8), f.boxRect.y + S(6),
                               f.boxRect.w - S(16), f.boxRect.h - S(12), TRUE);
        y += FormFieldH();
    }
    g_form.okRect = okR;
    g_form.cancelRect = cancelR;
}

void FormPaint(HWND hwnd) {
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(hwnd, &ps);
    RECT rc;
    GetClientRect(hwnd, &rc);
    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
    HGDIOBJ old = SelectObject(mem, bmp);
    {
        Graphics g(mem);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        FillRect(g, Rect(0, 0, rc.right, rc.bottom), kBg);
        for (size_t i = 0; i < g_form.fields->size(); i++) {
            FormField& f = (*g_form.fields)[i];
            DrawStr(g, f.label, f.labelRect, A().fSmall, kMuted, AL_RIGHT);
            if (f.type == 1) {
                FillRound(g, f.boxRect, S(8), kCard);
                StrokeRound(g, f.boxRect, S(8), kBorder, 1.0f);
                DrawStr(g, f.value, Rect(f.boxRect.x + S(12), f.boxRect.y, f.boxRect.w - S(40), f.boxRect.h),
                        A().fBody, kText, AL_RIGHT);
                int cx = f.boxRect.x + S(18), cy = f.boxRect.y + f.boxRect.h / 2;
                Pen pen(kMuted, 1.6f);
                g.DrawLine(&pen, cx - S(4), cy - S(2), cx, cy + S(3));
                g.DrawLine(&pen, cx, cy + S(3), cx + S(4), cy - S(2));
            } else {
                FillRound(g, f.boxRect, S(8), kCard);
                StrokeRound(g, f.boxRect, S(8), kBorder, 1.0f);
            }
        }
        Button ok; ok.id = 1; ok.r = g_form.okRect; ok.label = L"حفظ"; ok.kind = 0; ok.enabled = true;
        Button cancel; cancel.id = 2; cancel.r = g_form.cancelRect; cancel.label = L"إلغاء"; cancel.kind = 1;
        cancel.enabled = true;
        DrawButton(g, ok, g_form.hoverBtn == 1);
        DrawButton(g, cancel, g_form.hoverBtn == 2);
    }
    BitBlt(hdc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
    EndPaint(hwnd, &ps);
}

void FormAccept(HWND hwnd) {
    for (size_t i = 0; i < g_form.fields->size(); i++) {
        FormField& f = (*g_form.fields)[i];
        if (f.type != 1 && f.hwnd) {
            wchar_t buf[1024];
            buf[0] = 0;
            GetWindowTextW(f.hwnd, buf, 1023);
            f.value = buf;
        }
    }
    g_form.ok = true;
    DestroyWindow(hwnd);
}

LRESULT CALLBACK FormProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_PAINT: FormPaint(hwnd); return 0;
    case WM_MOUSEMOVE: {
        int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
        int hb = 0;
        if (g_form.okRect.Has(x, y)) hb = 1;
        else if (g_form.cancelRect.Has(x, y)) hb = 2;
        if (hb != g_form.hoverBtn) { g_form.hoverBtn = hb; InvalidateRect(hwnd, nullptr, FALSE); }
        return 0;
    }
    case WM_LBUTTONDOWN: {
        int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
        if (g_form.okRect.Has(x, y)) { FormAccept(hwnd); return 0; }
        if (g_form.cancelRect.Has(x, y)) { DestroyWindow(hwnd); return 0; }
        for (size_t i = 0; i < g_form.fields->size(); i++) {
            FormField& f = (*g_form.fields)[i];
            if (f.type == 1 && f.boxRect.Has(x, y)) {
                vector<wstring> items = f.items;
                int cur = 0;
                for (size_t k = 0; k < items.size(); k++) if (items[k] == f.value) cur = (int)k;
                size_t idx = i;
                ShowDropdown(f.boxRect, items, cur, [idx](int sel) {
                    if (idx < g_form.fields->size()) {
                        FormField& ff = (*g_form.fields)[idx];
                        if (sel >= 0 && sel < (int)ff.items.size()) {
                            ff.value = ff.items[sel];
                            InvalidateRect(g_form.hwnd, nullptr, FALSE);
                        }
                    }
                });
                return 0;
            }
        }
        return 0;
    }
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) DestroyWindow(hwnd);
        else if (wp == VK_RETURN) FormAccept(hwnd);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace

// public wrappers: the self test checks the same arithmetic
void DialogSizeForClient(DWORD style, DWORD exStyle, int clientW, int clientH, int& winW, int& winH) {
    SizeForClientImpl(style, exStyle, clientW, clientH, winW, winH);
}

void ComputeFormRects(int fieldCount, int clientW, int clientH, vector<Rect>& boxes,
                      Rect& okRect, Rect& cancelRect) {
    FormRectsImpl(fieldCount, clientW, clientH, boxes, okRect, cancelRect);
}

bool ShowFormDialog(HWND parent, const wstring& title, vector<FormField>& fields, wstring& errMsg) {
    (void)errMsg;
    if (A().testMode) return false;
    App& a = A();
    if (!g_formClassReady) {
        WNDCLASSEXW wc;
        ZeroMemory(&wc, sizeof(wc));
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = FormProc;
        wc.hInstance = a.inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        wc.lpszClassName = L"AttendanceForm";
        RegisterClassExW(&wc);
        g_formClassReady = true;
    }
    g_form.fields = &fields;
    g_form.ok = false;
    g_form.hoverBtn = 0;
    int clientW = S(470);
    // room for every field, then the button row, then a bottom margin
    int clientH = S(20) + (int)fields.size() * FormFieldH() + S(60) + S(14);
    int w = 0, h = 0;
    SizeForClientImpl(WS_POPUP | WS_CAPTION | WS_SYSMENU, 0, clientW, clientH, w, h);
    RECT pr;
    GetWindowRect(parent, &pr);
    int x = pr.left + ((pr.right - pr.left) - w) / 2;
    int y = pr.top + ((pr.bottom - pr.top) - h) / 2;
    HWND hwnd = CreateWindowExW(0, L"AttendanceForm", title.c_str(),
                                WS_POPUP | WS_CAPTION | WS_SYSMENU, x, y, w, h,
                                parent, nullptr, a.inst, nullptr);
    if (!hwnd) return false;
    g_form.hwnd = hwnd;
    RECT crc;
    GetClientRect(hwnd, &crc);
    for (size_t i = 0; i < fields.size(); i++) {
        FormField& f = fields[i];
        if (f.type == 1) continue;
        HWND h = CreateWindowExW(WS_EX_RTLREADING, L"EDIT", f.value.c_str(),
                                 WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | ES_RIGHT,
                                 0, 0, 10, 10, hwnd, (HMENU)(INT_PTR)(100 + i), a.inst, nullptr);
        if (h) {
            HFONT uf = GetUiFont();
            SendMessageW(h, WM_SETFONT, (WPARAM)(uf ? uf : GetStockObject(DEFAULT_GUI_FONT)), TRUE);
            f.hwnd = h;
        }
    }
    FormLayout(hwnd);
    EnableWindow(parent, FALSE);
    ShowWindow(hwnd, SW_SHOW);
    SetForegroundWindow(hwnd);
    if (!a.dialogShot.empty()) {
        wstring path = a.dialogShot;
        a.dialogShot.clear();
        PumpFor(350);
        CaptureWindowTo(hwnd, path);
        DestroyWindow(hwnd);
        EnableWindow(parent, TRUE);
        return false;
    }
    MSG msg;
    while (IsWindow(hwnd) && GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    EnableWindow(parent, TRUE);
    SetForegroundWindow(parent);
    return g_form.ok;
}

bool ShowInputBox(HWND parent, const wstring& title, wstring& value) {
    if (A().testMode) {
        if (A().testInputValue.empty()) return false;
        value = A().testInputValue;
        return true;
    }
    vector<FormField> f;
    FormField f1;
    f1.id = 1;
    f1.label = title;
    f1.type = 0;
    f1.value = value;
    f.push_back(f1);
    wstring err;
    if (!ShowFormDialog(parent, title, f, err)) return false;
    value = f[0].value;
    return true;
}

// ---------------- date picker ----------------
// A month calendar instead of typing an ISO date: the station user picks a day
// with the mouse, and a typed date in any common form is accepted as well.
namespace {

struct DatePickState {
    int year, month;      // the month on screen
    wstring sel;          // the chosen day (ISO)
    int hoverDay;
    int hoverBtn;         // 1 prev, 2 next, 3 today, 4 cancel, 5 ok
    bool done, ok;
    HWND hwnd;
    Rect titleR, prevR, nextR, weekR, grid, todayR, cancelR, okR;
    wstring typed;
    DatePickState() : year(2026), month(1), hoverDay(0), hoverBtn(0), done(false), ok(false),
                      hwnd(nullptr) {}
};

DatePickState g_dp;
bool g_dpClassReady = false;
bool g_dpTyping = false;

void DpLayout(HWND hwnd) {
    RECT rc;
    GetClientRect(hwnd, &rc);
    int pad = S(16);
    int w = rc.right - pad * 2;
    int bh = S(34);
    g_dp.titleR = Rect(pad + S(44), S(10), w - S(88), bh);
    g_dp.prevR = Rect(rc.right - pad - S(38), S(10), S(38), bh);      // previous month (right)
    g_dp.nextR = Rect(pad, S(10), S(38), bh);                          // next month (left)
    g_dp.weekR = Rect(pad, S(50), w, S(24));
    int gridTop = S(78);
    int footH = S(44);
    g_dp.grid = Rect(pad, gridTop, w, rc.bottom - gridTop - footH - S(10));
    g_dp.okR = Rect(rc.right - pad - S(120), rc.bottom - S(42), S(120), bh);
    g_dp.cancelR = Rect(rc.right - pad - S(120) - S(10) - S(100), rc.bottom - S(42), S(100), bh);
    g_dp.todayR = Rect(pad, rc.bottom - S(42), S(110), bh);
}

void DpMonthTitle(wstring& out) {
    out = ArabicMonthName(g_dp.month) + L" " + FormatInt(g_dp.year);
}

void DpCellRect(int index, Rect& out) {
    int cols = 7;
    int cellW = g_dp.grid.w / cols;
    int cellH = g_dp.grid.h / 6;
    int col = index % cols;
    int row = index / cols;
    out = Rect(g_dp.grid.right() - (col + 1) * cellW, g_dp.grid.y + row * cellH, cellW, cellH);
}

int DpFirstOffset() {
    wstring first = Fmt(L"%04d-%02d-01", g_dp.year, g_dp.month);
    int dw = DayOfWeekIso(first);          // 0 = Sunday
    return (dw + 1) % 7;                   // Saturday first, then Sunday ...
}

void DpPaint(HWND hwnd) {
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(hwnd, &ps);
    RECT rc;
    GetClientRect(hwnd, &rc);
    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
    HGDIOBJ old = SelectObject(mem, bmp);
    {
        Graphics g(mem);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        FillRect(g, Rect(0, 0, rc.right, rc.bottom), kBg);
        App& a = A();
        wstring title;
        DpMonthTitle(title);
        FillRect(g, Rect(0, 0, rc.right, S(46)), kHeaderBg);
        DrawStr(g, title, g_dp.titleR, a.fBold, kHeaderText, AL_CENTER);
        Button prev; prev.id = 1; prev.r = g_dp.prevR; prev.label = L"›"; prev.kind = 3;
        prev.enabled = true;
        Button next; next.id = 2; next.r = g_dp.nextR; next.label = L"‹"; next.kind = 3;
        next.enabled = true;
        DrawButton(g, prev, g_dp.hoverBtn == 1);
        DrawButton(g, next, g_dp.hoverBtn == 2);

        static const wchar_t* wd[7] = { L"السبت", L"الأحد", L"الاثنين", L"الثلاثاء",
                                        L"الأربعاء", L"الخميس", L"الجمعة" };
        int cellW = g_dp.grid.w / 7;
        for (int c = 0; c < 7; c++) {
            Rect cell(g_dp.grid.right() - (c + 1) * cellW, g_dp.weekR.y, cellW, g_dp.weekR.h);
            DrawStr(g, wd[c], cell, a.fSmall, kMuted, AL_CENTER);
        }

        int offset = DpFirstOffset();
        int days = DaysInMonthIso(g_dp.year, g_dp.month);
        wstring today = TodayIso();
        for (int d = 1; d <= days; d++) {
            Rect cell;
            DpCellRect(offset + d - 1, cell);
            Rect inner(cell.x + S(3), cell.y + S(3), cell.w - S(6), cell.h - S(6));
            wstring iso = Fmt(L"%04d-%02d-%02d", g_dp.year, g_dp.month, d);
            if (iso == g_dp.sel) FillRound(g, inner, S(8), kPrimary);
            else if (d == g_dp.hoverDay) FillRound(g, inner, S(8), kHover);
            else if (iso == today) StrokeRound(g, inner, S(8), kPrimary, 1.5f);
            Color text = (iso == g_dp.sel) ? C(255, 255, 255) : kText;
            DrawStr(g, FormatInt(d), inner, a.fBody, text, AL_CENTER);
        }

        Button todayBtn; todayBtn.id = 3; todayBtn.r = g_dp.todayR; todayBtn.label = L"اليوم";
        todayBtn.kind = 1; todayBtn.enabled = true;
        Button cancel; cancel.id = 4; cancel.r = g_dp.cancelR; cancel.label = L"إلغاء";
        cancel.kind = 1; cancel.enabled = true;
        Button ok; ok.id = 5; ok.r = g_dp.okR; ok.label = L"اختيار"; ok.kind = 0; ok.enabled = true;
        DrawButton(g, todayBtn, g_dp.hoverBtn == 3);
        DrawButton(g, cancel, g_dp.hoverBtn == 4);
        DrawButton(g, ok, g_dp.hoverBtn == 5);
        if (g_dpTyping) {
            DrawStr(g, L"اكتب التاريخ: 2026-12-22 أو 22/12/2026 ثم Enter",
                    Rect(S(16), rc.bottom - S(78), rc.right - S(32), S(24)), a.fSmall, kMuted, AL_RIGHT);
        }
    }
    BitBlt(hdc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
    EndPaint(hwnd, &ps);
}

void DpPick(const wstring& iso) {
    g_dp.sel = iso;
    g_dp.year = _wtoi(iso.substr(0, 4).c_str());
    g_dp.month = _wtoi(iso.substr(5, 2).c_str());
}

LRESULT CALLBACK DatePickProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_PAINT: DpPaint(hwnd); return 0;
    case WM_MOUSEMOVE: {
        int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
        int hb = 0;
        if (g_dp.prevR.Has(x, y)) hb = 1;
        else if (g_dp.nextR.Has(x, y)) hb = 2;
        else if (g_dp.todayR.Has(x, y)) hb = 3;
        else if (g_dp.cancelR.Has(x, y)) hb = 4;
        else if (g_dp.okR.Has(x, y)) hb = 5;
        int hd = 0;
        if (g_dp.grid.Has(x, y)) {
            int cellW = g_dp.grid.w / 7, cellH = g_dp.grid.h / 6;
            int col = (g_dp.grid.right() - x) / (cellW > 0 ? cellW : 1);
            int row = (y - g_dp.grid.y) / (cellH > 0 ? cellH : 1);
            int idx = row * 7 + col;
            int day = idx - DpFirstOffset() + 1;
            if (day >= 1 && day <= DaysInMonthIso(g_dp.year, g_dp.month)) hd = day;
        }
        if (hb != g_dp.hoverBtn || hd != g_dp.hoverDay) {
            g_dp.hoverBtn = hb; g_dp.hoverDay = hd;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }
    case WM_LBUTTONDOWN: {
        int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
        if (g_dp.prevR.Has(x, y)) {
            wstring ym = AddMonthsYm(Fmt(L"%04d-%02d", g_dp.year, g_dp.month), -1);
            g_dp.year = _wtoi(ym.substr(0, 4).c_str());
            g_dp.month = _wtoi(ym.substr(5, 2).c_str());
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        if (g_dp.nextR.Has(x, y)) {
            wstring ym = AddMonthsYm(Fmt(L"%04d-%02d", g_dp.year, g_dp.month), 1);
            g_dp.year = _wtoi(ym.substr(0, 4).c_str());
            g_dp.month = _wtoi(ym.substr(5, 2).c_str());
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        if (g_dp.todayR.Has(x, y)) {
            DpPick(TodayIso());
            g_dp.done = true; g_dp.ok = true;
            DestroyWindow(hwnd);
            return 0;
        }
        if (g_dp.cancelR.Has(x, y)) { DestroyWindow(hwnd); return 0; }
        if (g_dp.okR.Has(x, y)) {
            if (!g_dp.sel.empty()) { g_dp.done = true; g_dp.ok = true; }
            DestroyWindow(hwnd);
            return 0;
        }
        if (g_dp.grid.Has(x, y)) {
            int cellW = g_dp.grid.w / 7, cellH = g_dp.grid.h / 6;
            int col = (g_dp.grid.right() - x) / (cellW > 0 ? cellW : 1);
            int row = (y - g_dp.grid.y) / (cellH > 0 ? cellH : 1);
            int day = row * 7 + col - DpFirstOffset() + 1;
            if (day >= 1 && day <= DaysInMonthIso(g_dp.year, g_dp.month)) {
                DpPick(Fmt(L"%04d-%02d-%02d", g_dp.year, g_dp.month, day));
                g_dp.done = true; g_dp.ok = true;
                DestroyWindow(hwnd);
            }
        }
        return 0;
    }
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) DestroyWindow(hwnd);
        return 0;
    case WM_CHAR: {
        wchar_t ch = (wchar_t)wp;
        if (ch == 13) {
            wstring iso;
            if (ParseFlexibleDate(g_dp.typed, iso)) {
                DpPick(iso);
                g_dp.done = true; g_dp.ok = true;
                DestroyWindow(hwnd);
            }
            return 0;
        }
        if (ch == 8) { if (!g_dp.typed.empty()) g_dp.typed.erase(g_dp.typed.size() - 1); }
        else if ((ch >= L'0' && ch <= L'9') || ch == L'-' || ch == L'/') g_dp.typed += ch;
        g_dpTyping = !g_dp.typed.empty();
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace

bool ShowDatePicker(HWND parent, const wstring& currentIso, wstring& outIso) {
    App& a = A();
    if (a.testMode) { outIso = currentIso; return false; }
    if (!g_dpClassReady) {
        WNDCLASSEXW wc;
        ZeroMemory(&wc, sizeof(wc));
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = DatePickProc;
        wc.hInstance = a.inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = L"WorkLogDatePick";
        RegisterClassExW(&wc);
        g_dpClassReady = true;
    }
    wstring base = IsIsoDate(currentIso) ? currentIso : TodayIso();
    g_dp.year = _wtoi(base.substr(0, 4).c_str());
    g_dp.month = _wtoi(base.substr(5, 2).c_str());
    g_dp.sel = base;
    g_dp.typed.clear();
    g_dpTyping = false;
    g_dp.hoverDay = 0;
    g_dp.hoverBtn = 0;
    g_dp.done = false;
    g_dp.ok = false;

    int w = 0, h = 0;
    DialogSizeForClient(WS_POPUP | WS_CAPTION | WS_SYSMENU, WS_EX_DLGMODALFRAME | WS_EX_TOPMOST,
                        S(380), S(440), w, h);
    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    int x = (sw - w) / 2, y = (sh - h) / 2;
    g_dp.hwnd = CreateWindowExW(WS_EX_DLGMODALFRAME | WS_EX_TOPMOST, L"WorkLogDatePick", L"اختيار التاريخ",
                                WS_POPUP | WS_CAPTION | WS_SYSMENU, x, y, w, h, parent, nullptr,
                                a.inst, nullptr);
    if (!g_dp.hwnd) return false;
    DpLayout(g_dp.hwnd);
    ShowWindow(g_dp.hwnd, SW_SHOW);
    SetForegroundWindow(g_dp.hwnd);
    SetFocus(g_dp.hwnd);
    if (!a.dialogShot.empty()) {
        wstring path = a.dialogShot;
        a.dialogShot.clear();
        PumpFor(350);
        CaptureWindowTo(g_dp.hwnd, path);
        DestroyWindow(g_dp.hwnd);
        return false;
    }
    MSG msg;
    while (IsWindow(g_dp.hwnd) && GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (g_dp.done && g_dp.ok && !g_dp.sel.empty()) { outIso = g_dp.sel; return true; }
    return false;
}

// ---------------- order details ----------------
namespace {

struct DetailsState {
    WorkOrder order;
    wstring executors;
    bool edit;
    bool del;
    HWND hwnd;
    Rect editR, closeR, delR;
    int hoverBtn;
    DetailsState() : edit(false), del(false), hwnd(nullptr), hoverBtn(0) {}
};
DetailsState g_det;
bool g_detClassReady = false;

void DetLayout(HWND hwnd) {
    RECT rc;
    GetClientRect(hwnd, &rc);
    int pad = S(20);
    g_det.editR = Rect(rc.right - pad - S(150), rc.bottom - S(50), S(150), S(36));
    g_det.closeR = Rect(rc.right - pad - S(150) - S(10) - S(110), rc.bottom - S(50), S(110), S(36));
    g_det.delR = Rect(g_det.closeR.x - S(10) - S(150), rc.bottom - S(50), S(150), S(36));
}

void DetPaint(HWND hwnd) {
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(hwnd, &ps);
    RECT rc;
    GetClientRect(hwnd, &rc);
    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
    HGDIOBJ old = SelectObject(mem, bmp);
    {
        Graphics g(mem);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        FillRect(g, Rect(0, 0, rc.right, rc.bottom), kBg);
        App& a = A();
        const WorkOrder& o = g_det.order;
        FillRect(g, Rect(0, 0, rc.right, S(50)), kHeaderBg);
        DrawStr(g, L"تفاصيل العمل " + o.number,
                Rect(S(20), S(8), rc.right - S(40), S(34)), a.fTitle, kHeaderText, AL_RIGHT);
        int pad = S(20);
        int y = S(62);
        struct Row { wstring label; wstring value; };
        vector<Row> rows;
        Row r1; r1.label = L"التاريخ"; r1.value = DateWithDay(o.date); rows.push_back(r1);
        Row r2; r2.label = L"المعدة"; r2.value = o.equipmentName; rows.push_back(r2);
        Row r3; r3.label = L"نوع العمل"; r3.value = o.workType; rows.push_back(r3);
        Row r4; r4.label = L"الحالة"; r4.value = o.status; rows.push_back(r4);
        Row r5; r5.label = L"الوردية"; r5.value = o.shift; rows.push_back(r5);
        Row r6; r6.label = L"المنفذين"; r6.value = g_det.executors; rows.push_back(r6);
        Row r7; r7.label = L"المدة"; r7.value = FormatNum(o.hours, 2) + L" ساعة"; rows.push_back(r7);
        int halfW = (rc.right - pad * 2 - S(16)) / 2;
        for (size_t i = 0; i < rows.size(); i++) {
            int col = (int)(i % 2);
            int line = (int)(i / 2);
            int x = (col == 0) ? (rc.right - pad - halfW) : pad;
            Rect cell(x, y + S(46) * line, halfW, S(42));
            DrawStr(g, rows[i].label, Rect(cell.x, cell.y, cell.w, S(16)), a.fSmall, kMuted, AL_RIGHT);
            DrawStr(g, rows[i].value.empty() ? wstring(L"—") : rows[i].value,
                    Rect(cell.x, cell.y + S(16), cell.w, S(24)), a.fBold, kText, AL_RIGHT);
        }
        int descTop = y + S(46) * 4 + S(6);
        int descH = rc.bottom - S(64) - descTop;
        if (descH < S(90)) descH = S(90);
        Rect card(pad, descTop, rc.right - pad * 2, descH);
        FillRound(g, card, S(10), kCard);
        StrokeRound(g, card, S(10), kBorder, 1.0f);
        DrawStr(g, L"وصف العمل", Rect(card.x + S(14), card.y + S(8), card.w - S(28), S(18)),
                a.fSmall, kMuted, AL_RIGHT);
        DrawStrWrap(g, o.description.empty() ? wstring(L"—") : o.description,
                    Rect(card.x + S(14), card.y + S(28), card.w - S(28), card.h - S(38)),
                    a.fBody, kText, AL_RIGHT, VA_TOP);
        if (!o.stopReason.empty()) {
            DrawStr(g, L"سبب التوقف: " + o.stopReason,
                    Rect(card.x + S(14), card.bottom() - S(26), card.w - S(28), S(22)),
                    a.fSmall, C(0xB4, 0x53, 0x09), AL_RIGHT);
        }
        Button ed; ed.id = 1; ed.r = g_det.editR; ed.label = L"تعديل العمل"; ed.kind = 0; ed.enabled = true;
        Button cl; cl.id = 2; cl.r = g_det.closeR; cl.label = L"إغلاق"; cl.kind = 1; cl.enabled = true;
        Button dl; dl.id = 3; dl.r = g_det.delR; dl.label = L"حذف العمل"; dl.kind = 2; dl.enabled = true;
        DrawButton(g, ed, g_det.hoverBtn == 1);
        DrawButton(g, cl, g_det.hoverBtn == 2);
        DrawButton(g, dl, g_det.hoverBtn == 3);
    }
    BitBlt(hdc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
    EndPaint(hwnd, &ps);
}

LRESULT CALLBACK DetailsProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_PAINT: DetPaint(hwnd); return 0;
    case WM_MOUSEMOVE: {
        int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
        int hb = 0;
        if (g_det.editR.Has(x, y)) hb = 1;
        else if (g_det.closeR.Has(x, y)) hb = 2;
        else if (g_det.delR.Has(x, y)) hb = 3;
        if (hb != g_det.hoverBtn) { g_det.hoverBtn = hb; InvalidateRect(hwnd, nullptr, FALSE); }
        return 0;
    }
    case WM_LBUTTONDOWN: {
        int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
        if (g_det.editR.Has(x, y)) { g_det.edit = true; DestroyWindow(hwnd); return 0; }
        if (g_det.delR.Has(x, y)) { g_det.del = true; DestroyWindow(hwnd); return 0; }
        if (g_det.closeR.Has(x, y)) { DestroyWindow(hwnd); return 0; }
        return 0;
    }
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) DestroyWindow(hwnd);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace

void ShowOrderDetails(HWND parent, const WorkOrder& o, bool& editRequested, bool& deleteRequested) {
    App& a = A();
    editRequested = false;
    deleteRequested = false;
    if (a.testMode) return;
    if (!g_detClassReady) {
        WNDCLASSEXW wc;
        ZeroMemory(&wc, sizeof(wc));
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = DetailsProc;
        wc.hInstance = a.inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = L"WorkLogDetails";
        RegisterClassExW(&wc);
        g_detClassReady = true;
    }
    g_det.order = o;
    g_det.edit = false;
    g_det.del = false;
    g_det.hoverBtn = 0;
    g_det.executors.clear();
    {
        vector<wstring> ids, names;
        wstring err;
        if (a.db.OrderExecutors(o.id, ids, names, err)) {
            for (size_t i = 0; i < names.size(); i++) {
                if (i) g_det.executors += L"، ";
                g_det.executors += names[i];
            }
        }
    }
    int w = 0, h = 0;
    DialogSizeForClient(WS_POPUP | WS_CAPTION | WS_SYSMENU, WS_EX_DLGMODALFRAME,
                        S(640), S(560), w, h);
    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    if (w > sw - S(40)) w = sw - S(40);
    if (h > sh - S(60)) h = sh - S(60);
    g_det.hwnd = CreateWindowExW(WS_EX_DLGMODALFRAME, L"WorkLogDetails", L"تفاصيل العمل",
                                 WS_POPUP | WS_CAPTION | WS_SYSMENU, (sw - w) / 2, (sh - h) / 2,
                                 w, h, parent, nullptr, a.inst, nullptr);
    if (!g_det.hwnd) return;
    DetLayout(g_det.hwnd);
    ShowWindow(g_det.hwnd, SW_SHOW);
    SetForegroundWindow(g_det.hwnd);
    if (!a.dialogShot.empty()) {
        wstring path = a.dialogShot;
        a.dialogShot.clear();
        PumpFor(350);
        CaptureWindowTo(g_det.hwnd, path);
        DestroyWindow(g_det.hwnd);
        editRequested = false;
        deleteRequested = false;
        return;
    }
    MSG msg;
    while (IsWindow(g_det.hwnd) && GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    editRequested = g_det.edit;
    deleteRequested = g_det.del;
}

}  // namespace ui
