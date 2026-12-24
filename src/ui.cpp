#include "ui.h"
#include "resource.h"

using namespace Gdiplus;

namespace ui {

// ---------------- palette (all values come from theme.h) ----------------

const Theme* T = &kThemeFormat7;
Color kBg, kCard, kText, kMuted, kPrimary, kPrimaryHover, kBorder, kFieldBorder;
Color kRowSep, kHover, kSel, kAltRow, kHeaderBg, kHeaderText, kHeaderSub;
Color kTableHeadBg, kTableHeadText, kStatusText, kDisabledBg, kDisabledText;
Color kGreen, kRed, kHintBg, kHintText, kGhostHover, kDangerSoftBg, kDangerSoftBorder;

void ApplyTheme(int index) {
    if (index < 0 || index >= kThemeCount) index = WL_THEME_DEFAULT;
    T = kThemes[index];
    kBg = T->bg; kCard = T->card; kText = T->text; kMuted = T->muted;
    kPrimary = T->primary; kPrimaryHover = T->primaryHover; kBorder = T->border;
    kFieldBorder = T->fieldBorder; kRowSep = T->rowSep; kHover = T->hover;
    kSel = T->sel; kAltRow = T->altRow; kHeaderBg = T->headerBg;
    kHeaderText = T->headerText; kHeaderSub = T->headerSub;
    kTableHeadBg = T->tableHeadBg; kTableHeadText = T->tableHeadText;
    kStatusText = T->statusText; kDisabledBg = T->disabledBg;
    kDisabledText = T->disabledText; kGreen = T->green; kRed = T->red;
    kHintBg = T->hintBg; kHintText = T->hintText; kGhostHover = T->ghostHover;
    kDangerSoftBg = T->dangerSoftBg; kDangerSoftBorder = T->dangerSoftBorder;
}

int ThemeIndexFromName(const wstring& name) {
    for (int i = 0; i < kThemeCount; i++) {
        if (EqualsNoCase(name, kThemes[i]->id) || EqualsNoCase(name, kThemes[i]->label)) return i;
    }
    return -1;
}

wstring ThemeName(int index) {
    if (index < 0 || index >= kThemeCount) return wstring();
    return wstring(kThemes[index]->id);
}

static App* g_app = nullptr;
static Rect g_tabRects[7];
static int g_headerH, g_tabsH, g_statusH;
static ULONG_PTR g_gdiplusToken = 0;
static HFONT g_uiFont = nullptr;

App::App()
    : hwnd(nullptr), inst(nullptr), dpi(96), scale(1.0), width(1280), height(820),
      screen(SC_HOME), fBody(nullptr), fSmall(nullptr), fBold(nullptr),
      fTitle(nullptr), fNum(nullptr), fTab(nullptr), fHuge(nullptr), hotButton(-1),
      homeSel(-1), logTrash(false), logPage(0), logPageSize(20), logSel(-1),
      eqHistoryCount(0), countEquipment(0), countOrders(0), countExecutors(0), countDeleted(0),
      setFocus(0), testMode(false), testDropdownIndex(0), testDialogOk(false), formKeep(false) {}

App& A() {
    static App inst;
    return inst;
}

int S(int v) { return (int)(v * A().scale + 0.5); }
Color C(int r, int g, int b) { return Color(255, (BYTE)r, (BYTE)g, (BYTE)b); }
Color CA(int r, int g, int b, int a) { return Color((BYTE)a, (BYTE)r, (BYTE)g, (BYTE)b); }

bool HasArabic(const wstring& s) {
    for (size_t i = 0; i < s.size(); i++) {
        wchar_t c = s[i];
        if ((c >= 0x0600 && c <= 0x06FF) || (c >= 0x0750 && c <= 0x077F) || (c >= 0xFB50 && c <= 0xFEFF)) return true;
    }
    return false;
}

// ---------------- table ----------------
void Table::Set(const Rect& r, const vector<Column>& c, int hh, int rh) {
    area = r; cols = c; headerH = hh; rowH = rh;
    // In a narrow window the fixed column widths can add up to more than the table
    // has, and the rightmost column then falls outside the frame. Take the
    // difference off every column in proportion to what it can spare, with a floor,
    // so the whole row stays inside the table.
    int total = 0;
    for (size_t i = 0; i < cols.size(); i++) total += S(cols[i].width);
    if (total <= area.w || total <= 0) return;
    const int floorW = S(56);
    int room = 0;
    for (size_t i = 0; i < cols.size(); i++) {
        int w = S(cols[i].width);
        if (w > floorW) room += w - floorW;
    }
    if (room <= 0) return;
    int cut = total - area.w;
    if (cut > room) cut = room;
    double sc = A().scale > 0 ? A().scale : 1.0;
    for (size_t i = 0; i < cols.size(); i++) {
        int w = S(cols[i].width);
        if (w <= floorW) continue;
        int take = (int)((long long)(w - floorW) * cut / room);
        if (take < 1) take = 1;
        if (take > w - floorW) take = w - floorW;
        cols[i].width = (int)((w - take) / sc + 0.5);
    }
}
int Table::RowsVisible() const {
    int body = area.h - headerH;
    if (rowH <= 0) return 0;
    int n = body / rowH;
    return n < 0 ? 0 : n;
}
int Table::ColW(int col) const {
    if (col < 0 || col >= (int)cols.size()) return 0;
    return S(cols[col].width);
}
int Table::ColX(int col) const {
    int x = area.right();
    for (int i = 0; i < col; i++) x -= ColW(i);
    return x - ColW(col);
}
Rect Table::HeaderRect() const { return Rect(area.x, area.y, area.w, headerH); }
Rect Table::RowRect(int row) const {
    int y = area.y + headerH + (row - scroll) * rowH;
    return Rect(area.x, y, area.w, rowH);
}
Rect Table::CellRect(int row, int col) const {
    Rect rr = RowRect(row);
    return Rect(ColX(col), rr.y, ColW(col), rr.h);
}
int Table::RowAt(int px, int py) const {
    if (!area.Has(px, py)) return -1;
    if (py < area.y + headerH) return -1;
    int idx = scroll + (py - area.y - headerH) / rowH;
    if (idx < 0 || idx >= rowCount) return -1;
    return idx;
}
int Table::ColAt(int px, int py) const {
    if (!area.Has(px, py)) return -1;
    for (int i = 0; i < (int)cols.size(); i++) {
        if (px >= ColX(i) && px < ColX(i) + ColW(i)) return i;
    }
    return -1;
}
void Table::Clamp() {
    if (scroll < 0) scroll = 0;
    int vis = RowsVisible();
    int maxScroll = rowCount - vis;
    if (maxScroll < 0) maxScroll = 0;
    if (scroll > maxScroll) scroll = maxScroll;
}

// ---------------- on-screen text quality ----------------
// 0 is the rendering the program has always used and stays the default: GDI+
// DrawString, TextRenderingHintClearTypeGridFit, PixelOffsetModeHalf, Tahoma 9pt.
// 1 grey antialiasing + half pixel, 2 grey antialiasing, 3 ClearType without the
// half pixel offset, 4 GDI DrawTextW (TextRenderer) with the same Tahoma font and
// size. Modes 1..4 exist only behind --textmode, for comparing renders.
static int g_textMode = 0;
static int g_shotW = 0, g_shotH = 0;

void SetTextMode(int mode) { if (mode >= 0 && mode <= 4) g_textMode = mode; }
void SetShotSize(int w, int h) { g_shotW = w; g_shotH = h; }

void SetTextQuality(Graphics& g) {
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    switch (g_textMode) {
    case 0:
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
        break;
    case 2:
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        g.SetPixelOffsetMode(PixelOffsetModeNone);
        break;
    case 3:
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        g.SetPixelOffsetMode(PixelOffsetModeNone);
        break;
    default:
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
        break;
    }
}

// Mode 4: the same Tahoma, the same point size, the same box and alignment, but
// drawn by GDI's DrawTextW (what a WinForms TextRenderer does) instead of GDI+
// DrawString. GDI hints stems to the pixel grid with ClearType, GDI+ does not.
// Only reachable through --textmode 4; the default path never comes here.
static void DrawStrGdi(Graphics& g, const wstring& s, const Rect& r, Font* f, const Color& c,
                       int align, int valign, bool wrap) {
    if (!f || s.empty()) return;
    HDC hdc = g.GetHDC();
    if (!hdc) return;
    LOGFONTW lf;
    HFONT hf = nullptr;
    if (f->GetLogFontW(&g, &lf) == Ok) {
        lf.lfQuality = CLEARTYPE_QUALITY;
        hf = CreateFontIndirectW(&lf);
    }
    HGDIOBJ old = hf ? SelectObject(hdc, hf) : nullptr;
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(c.GetR(), c.GetG(), c.GetB()));
    UINT flags = DT_NOPREFIX;
    if (wrap) {
        flags |= DT_WORDBREAK;
        if (valign == VA_TOP) flags |= DT_TOP;
    } else {
        flags |= DT_SINGLELINE | DT_END_ELLIPSIS;
        flags |= (valign == VA_TOP) ? DT_TOP : DT_VCENTER;
    }
    if (HasArabic(s)) flags |= DT_RTLREADING;
    switch (align) {
    case AL_RIGHT: flags |= DT_RIGHT; break;
    case AL_LEFT: flags |= DT_LEFT; break;
    default: flags |= DT_CENTER; break;
    }
    RECT rc = { r.x, r.y, r.x + r.w, r.y + r.h };
    DrawTextW(hdc, s.c_str(), (INT)s.size(), &rc, flags);
    if (hf) { SelectObject(hdc, old); DeleteObject(hf); }
    g.ReleaseHDC(hdc);
}

// ---------------- drawing ----------------
void FillRect(Graphics& g, const Rect& r, const Color& c) {
    SolidBrush b(c);
    g.FillRectangle(&b, r.x, r.y, r.w, r.h);
}

static void BuildRoundPath(GraphicsPath& p, const Rect& r, int radius) {
    int d = radius * 2;
    if (d > r.w) d = r.w;
    if (d > r.h) d = r.h;
    if (d < 2) { p.AddRectangle(RectF((REAL)r.x, (REAL)r.y, (REAL)r.w, (REAL)r.h)); return; }
    p.AddArc(r.x, r.y, d, d, 180, 90);
    p.AddArc(r.x + r.w - d, r.y, d, d, 270, 90);
    p.AddArc(r.x + r.w - d, r.y + r.h - d, d, d, 0, 90);
    p.AddArc(r.x, r.y + r.h - d, d, d, 90, 90);
    p.CloseFigure();
}

void FillRound(Graphics& g, const Rect& r, int radius, const Color& c) {
    GraphicsPath p(FillModeAlternate);
    BuildRoundPath(p, r, radius);
    SolidBrush b(c);
    g.FillPath(&b, &p);
}

void StrokeRound(Graphics& g, const Rect& r, int radius, const Color& c, float width) {
    GraphicsPath p(FillModeAlternate);
    BuildRoundPath(p, r, radius);
    Pen pen(c, width);
    g.DrawPath(&pen, &p);
}

void DrawStr(Graphics& g, const wstring& s, const Rect& r, Font* f, const Color& c,
             int align, int valign) {
    if (!f || s.empty()) return;
    if (g_textMode == 4) { DrawStrGdi(g, s, r, f, c, align, valign, false); return; }
    StringFormat sf;
    sf.SetFormatFlags(StringFormatFlagsNoWrap | StringFormatFlagsNoClip);
    if (HasArabic(s)) sf.SetFormatFlags(sf.GetFormatFlags() | StringFormatFlagsDirectionRightToLeft);
    sf.SetTrimming(StringTrimmingEllipsisCharacter);
    sf.SetLineAlignment(valign == VA_TOP ? StringAlignmentNear : StringAlignmentCenter);
    switch (align) {
    case AL_RIGHT: sf.SetAlignment(StringAlignmentNear); break;
    case AL_LEFT: sf.SetAlignment(StringAlignmentFar); break;
    default: sf.SetAlignment(StringAlignmentCenter); break;
    }
    SolidBrush b(c);
    RectF rf((REAL)r.x, (REAL)r.y, (REAL)r.w, (REAL)r.h);
    g.DrawString(s.c_str(), (INT)s.size(), f, rf, &sf, &b);
}

// The same text box, but the words wrap inside it instead of being cut with an
// ellipsis: used for the work description and the stop reason.
void DrawStrWrap(Graphics& g, const wstring& s, const Rect& r, Font* f, const Color& c,
                 int align, int valign) {
    if (!f || s.empty()) return;
    if (g_textMode == 4) { DrawStrGdi(g, s, r, f, c, align, valign, true); return; }
    StringFormat sf;
    sf.SetFormatFlags(0);
    if (HasArabic(s)) sf.SetFormatFlags(sf.GetFormatFlags() | StringFormatFlagsDirectionRightToLeft);
    sf.SetTrimming(StringTrimmingEllipsisWord);
    sf.SetLineAlignment(valign == VA_TOP ? StringAlignmentNear : StringAlignmentCenter);
    switch (align) {
    case AL_RIGHT: sf.SetAlignment(StringAlignmentNear); break;
    case AL_LEFT: sf.SetAlignment(StringAlignmentFar); break;
    default: sf.SetAlignment(StringAlignmentCenter); break;
    }
    SolidBrush b(c);
    RectF rf((REAL)r.x, (REAL)r.y, (REAL)r.w, (REAL)r.h);
    g.DrawString(s.c_str(), (INT)s.size(), f, rf, &sf, &b);
}

// status + work-type pills: dark text on a light tint of the same colour, with a
// border, so they stay readable from a desk distance
static void StatusColors(const wstring& status, Color& bg, Color& fg, Color& border) {
    if (status == kStatusDone) { bg = T->bPresentBg; fg = T->bPresentFg; border = C(0xB9, 0xE3, 0xC7); }
    else if (status == kStatusStopped) { bg = T->bAbsentBg; fg = T->bAbsentFg; border = C(0xF0, 0xC2, 0xBE); }
    else if (status == kStatusRunning) { bg = T->bLeaveBg; fg = T->bLeaveFg; border = C(0xBF, 0xD3, 0xFB); }
    else { bg = T->bDefaultBg; fg = T->bDefaultFg; border = T->border; }
}

static void TypeColors(const wstring& type, Color& bg, Color& fg, Color& border) {
    if (type == kTypePreventive) { bg = C(0xE0, 0xF2, 0xFE); fg = C(0x0E, 0x60, 0x8A); border = C(0xBA, 0xE0, 0xFD); }
    else if (type == kTypeCorrective) { bg = C(0xFE, 0xE2, 0xE2); fg = C(0x99, 0x1B, 0x1B); border = C(0xFB, 0xC0, 0xC0); }
    else if (type == kTypeTest) { bg = C(0xED, 0xE9, 0xFE); fg = C(0x5B, 0x21, 0xB6); border = C(0xDD, 0xD6, 0xFE); }
    else if (type == kTypeInspection) { bg = C(0xCC, 0xFB, 0xF1); fg = C(0x0F, 0x76, 0x6E); border = C(0x99, 0xF6, 0xE4); }
    else if (type == kTypeModification) { bg = C(0xFF, 0xED, 0xD5); fg = C(0x9A, 0x34, 0x12); border = C(0xFD, 0xD9, 0xA8); }
    else { bg = T->bDefaultBg; fg = T->bDefaultFg; border = T->border; }
}

void DrawPill(Graphics& g, const Rect& cell, const wstring& text, const Color& bg,
              const Color& fg, const Color& border) {
    if (text.empty()) return;
    int h = S(26);
    int w = S(94);
    if (w > cell.w - S(8)) w = cell.w - S(8);
    int x = cell.x + cell.w - w - S(10);
    int y = cell.y + (cell.h - h) / 2;
    Rect pill(x, y, w, h);
    FillRound(g, pill, S(6), bg);
    StrokeRound(g, pill, S(6), border, 1.0f);
    DrawStr(g, text, Rect(pill.x, pill.y, pill.w, pill.h), A().fSmall, fg, AL_CENTER);
}

void DrawStatusPill(Graphics& g, const Rect& cell, const wstring& status) {
    Color bg, fg, border;
    StatusColors(status, bg, fg, border);
    DrawPill(g, cell, status, bg, fg, border);
}

void DrawTypePill(Graphics& g, const Rect& cell, const wstring& type) {
    Color bg, fg, border;
    TypeColors(type, bg, fg, border);
    DrawPill(g, cell, type, bg, fg, border);
}

void DrawTableCard(Graphics& g, const Table& t) {
    FillRound(g, t.area, S(10), kCard);
    Rect head = t.HeaderRect();
    GraphicsPath hp;
    SolidBrush hb(kTableHeadBg);
    Rect headInner(t.area.x, t.area.y, t.area.w, t.headerH + S(8));
    FillRound(g, headInner, S(10), kTableHeadBg);
    FillRect(g, Rect(t.area.x, t.area.y + t.headerH - S(1), t.area.w, S(1)), kBorder);
    for (size_t i = 0; i < t.cols.size(); i++) {
        Rect c(t.ColX((int)i), head.y, t.ColW((int)i), head.h);
        DrawStr(g, t.cols[i].title, Rect(c.x + S(10), c.y, c.w - S(20), c.h), A().fSmall, kTableHeadText,
                t.cols[i].align);
    }
}

void DrawEmptyRow(Graphics& g, const Table& t, const wstring& text) {
    Rect r(t.area.x, t.area.y + t.headerH, t.area.w, t.rowH * 2);
    DrawStr(g, text, r, A().fBody, kMuted, AL_CENTER);
}

int TabAt(int x, int y) {
    for (int i = 0; i < SC_COUNT; i++) if (g_tabRects[i].Has(x, y)) return i;
    return -1;
}

void DrawButton(Graphics& g, const Button& b, bool hot) {
    if (b.kind == 5) {
        // the one date field: the whole «الثلاثاء 22 ديسمبر 2026» sits inside the box
        FillRound(g, b.r, S(8), hot ? kHover : kCard);
        StrokeRound(g, b.r, S(8), kFieldBorder, 1.0f);
        Gdiplus::Font* f = b.label.size() > 18 ? A().fSmall : A().fBody;
        DrawStr(g, b.label, Rect(b.r.x + S(12), b.r.y, b.r.w - S(24), b.r.h), f, kText, AL_CENTER);
        return;
    }
    if (b.kind == 4) {
        // combo box: a field that shows the current value and opens a list
        FillRound(g, b.r, S(8), hot ? kHover : kCard);
        StrokeRound(g, b.r, S(8), kFieldBorder, 1.0f);
        DrawStr(g, b.label, Rect(b.r.x + S(10), b.r.y, b.r.w - S(42), b.r.h), A().fBody, kText, AL_RIGHT);
        int cx = b.r.x + S(20), cy = b.r.y + b.r.h / 2;
        Pen pen(kMuted, 1.6f);
        g.DrawLine(&pen, cx - S(5), cy - S(3), cx, cy + S(3));
        g.DrawLine(&pen, cx, cy + S(3), cx + S(5), cy - S(3));
        return;
    }
    Color fill, text, border;
    if (b.kind == 0) {
        fill = b.enabled ? (hot ? kPrimaryHover : kPrimary) : kDisabledBg;
        text = C(0xFF, 0xFF, 0xFF);
        border = fill;
    } else if (b.kind == 2) {
        fill = hot ? kDangerSoftBg : kCard;
        text = b.enabled ? kRed : kDisabledText;
        border = kDangerSoftBorder;
    } else if (b.kind == 3) {
        fill = hot ? kGhostHover : kCard;
        text = b.enabled ? kPrimary : kDisabledText;
        border = kBorder;
    } else {
        fill = hot ? kHover : kCard;
        text = b.enabled ? kText : kDisabledText;
        border = kBorder;
    }
    FillRound(g, b.r, S(8), fill);
    StrokeRound(g, b.r, S(8), border, 1.0f);
    DrawStr(g, b.label, b.r, A().fBold, text, AL_CENTER);
}

// ---------------- widget management ----------------
void ClearWidgets() {
    App& a = A();
    a.buttons.clear();
    DestroyFields();
    a.hotButton = -1;
}

void DestroyFields() {
    App& a = A();
    for (size_t i = 0; i < a.fields.size(); i++) {
        if (a.fields[i].hwnd) DestroyWindow(a.fields[i].hwnd);
    }
    a.fields.clear();
}

void AddButton(int id, const Rect& r, const wstring& label, int kind, bool enabled) {
    App& a = A();
    Button b;
    b.id = id; b.r = r; b.label = label; b.kind = kind; b.enabled = enabled;
    a.buttons.push_back(b);
}

void AddField(int id, const Rect& r, const wstring& value, bool password, bool multiline) {
    App& a = A();
    for (size_t i = 0; i < a.fields.size(); i++) {
        if (a.fields[i].id == id) {
            a.fields[i].r = r;
            MoveWindow(a.fields[i].hwnd, r.x, r.y, r.w, r.h, TRUE);
            return;
        }
    }
    DWORD style = WS_CHILD | WS_VISIBLE | ES_RIGHT;
    if (multiline) style |= ES_MULTILINE | ES_WANTRETURN | ES_AUTOVSCROLL;
    else style |= ES_AUTOHSCROLL;
    if (password) style |= ES_PASSWORD;
    HWND h = CreateWindowExW(WS_EX_RTLREADING | WS_EX_NOPARENTNOTIFY, L"EDIT", value.c_str(),
                             style, r.x, r.y, r.w, r.h, a.hwnd, (HMENU)(INT_PTR)id, a.inst, nullptr);
    if (!h) return;
    if (g_uiFont) SendMessageW(h, WM_SETFONT, (WPARAM)g_uiFont, TRUE);
    SendMessageW(h, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(S(6), S(6)));
    Field f;
    f.id = id; f.hwnd = h; f.r = r; f.value = value;
    a.fields.push_back(f);
}

wstring FieldValue(int id) {
    App& a = A();
    for (size_t i = 0; i < a.fields.size(); i++) {
        if (a.fields[i].id == id) {
            wchar_t buf[1024];
            buf[0] = 0;
            GetWindowTextW(a.fields[i].hwnd, buf, 1023);
            return wstring(buf);
        }
    }
    return wstring();
}

void SetFieldValue(int id, const wstring& v) {
    App& a = A();
    for (size_t i = 0; i < a.fields.size(); i++) {
        if (a.fields[i].id == id) {
            SetWindowTextW(a.fields[i].hwnd, v.c_str());
            a.fields[i].value = v;
            return;
        }
    }
}

// ---------------- frame ----------------
static const wchar_t* kTabTitles[SC_COUNT] = {
    L"لوحة اليوم", L"تسجيل عمل", L"سجل الأعمال", L"تاريخ المعدة", L"الإعدادات", L"التقارير"
};
static const int kTabWidths[SC_COUNT] = { 110, 110, 118, 118, 104, 96 };


// One place computes the frame geometry. It is called from WM_SIZE, from every
// layout and from every click, so the tab that is drawn and the tab that is hit
// are always the same rectangle (before, it was only computed while painting,
// so a click that arrived before the repaint landed on the old tab).
void ComputeFrame() {
    App& a = A();
    g_headerH = S(64);
    g_tabsH = S(46);
    g_statusH = S(28);
    int pad = S(20);
    int avail = a.width - pad * 2;
    if (avail < S(360)) avail = S(360);
    int w = avail / SC_COUNT;                  // equal share for every tab
    int x = a.width - pad;                     // right to left
    for (int i = 0; i < SC_COUNT; i++) {
        int tw = (i == SC_COUNT - 1) ? (x - pad) : w;
        if (tw < S(64)) tw = S(64);
        x -= tw;
        g_tabRects[i] = Rect(x, g_headerH, tw, g_tabsH);
    }
}

Rect TabRect(int i) {
    if (i < 0 || i >= SC_COUNT) return Rect();
    return g_tabRects[i];
}

void DrawFrame(Graphics& g) {
    App& a = A();
    ComputeFrame();
    FillRect(g, Rect(0, 0, a.width, a.height), kBg);
    // header
    FillRect(g, Rect(0, 0, a.width, g_headerH), kHeaderBg);
    FillRect(g, Rect(0, g_headerH - S(1), a.width, S(1)), kBorder);
    int pad = S(20);
    int innerW = a.width - pad * 2;
    int titleW = innerW * 58 / 100;
    int dateW = innerW - titleW - S(24);
    if (dateW < S(200)) dateW = S(200);
    // right side: title
    Rect titleR(a.width - pad - titleW, S(10), titleW, S(26));
    DrawStr(g, L"سجل الأعمال اليومية", titleR, a.fTitle, C(255, 255, 255), AL_RIGHT);
    Rect subR(a.width - pad - titleW, S(34), titleW, S(20));
    DrawStr(g, L"محطة أبوقير الجديدة · إدارة GIS — نسخة سطح المكتب", subR, a.fSmall, kHeaderSub, AL_RIGHT);
    // left side: the date in context — the selected attendance date on that screen,
    // today everywhere else
    wstring headerDate = TodayIso();
    if (a.screen == SC_HOME && IsIsoDate(a.homeDate)) headerDate = a.homeDate;
    else if (a.screen == SC_NEW && IsIsoDate(a.formDate)) headerDate = a.formDate;
    else if (a.screen == SC_REPORTS && IsIsoDate(a.repDate)) headerDate = a.repDate;
    // One unified date line, same Arabic format as every date field in the app.
    // The old small ISO line ("2026-12-22 (الثلاثاء)") is gone for good.
    Rect dateR(pad, S(22), dateW, S(22));
    DrawStr(g, ArabicLongDate(headerDate), dateR, a.fBold, kHeaderText, AL_LEFT);

    // tabs
    FillRect(g, Rect(0, g_headerH, a.width, g_tabsH), kHeaderBg);
    FillRect(g, Rect(0, g_headerH + g_tabsH - S(1), a.width, S(1)), kBorder);
    for (int i = 0; i < SC_COUNT; i++) {
        bool active = (a.screen == i);
        Rect r = g_tabRects[i];
        if (active) {
            FillRound(g, Rect(r.x + S(6), r.y + S(6), r.w - S(12), r.h - S(12)), S(8), kPrimary);
        }
        DrawStr(g, kTabTitles[i], r, a.fTab, active ? C(255, 255, 255) : kHeaderText, AL_CENTER);
    }

    // status bar
    FillRect(g, Rect(0, a.height - g_statusH, a.width, g_statusH), kCard);
    FillRect(g, Rect(0, a.height - g_statusH, a.width, S(1)), kBorder);
    wstring status = a.statusMsg.empty() ? (L"قاعدة البيانات: " + a.dbPath) : a.statusMsg;
    DrawStr(g, status, Rect(pad, a.height - g_statusH, a.width - pad * 2, g_statusH), a.fSmall,
            kMuted, AL_RIGHT);
    DrawStr(g, L"سجل الأعمال · native Win32", Rect(pad, a.height - g_statusH, S(260), g_statusH),
            a.fSmall, kStatusText, AL_LEFT);
}

void DrawContent(Graphics& g) {
    App& a = A();
    int top = g_headerH + g_tabsH;
    int bottom = a.height - g_statusH;
    GraphicsState st = g.Save();
    g.SetClip(Gdiplus::Rect(0, top, a.width, bottom - top));
    switch (a.screen) {
    case SC_HOME: DrawHome(g); break;
    case SC_NEW: DrawNewOrder(g); break;
    case SC_LOG: DrawLog(g); break;
    case SC_EQUIPMENT: DrawEquipment(g); break;
    case SC_SETTINGS: DrawSettings(g); break;
    case SC_REPORTS: DrawReports(g); break;
    default: break;
    }
    g.Restore(st);
    // a box behind every native EDIT so the fields read as fields (and show up in the
    // rendered screenshots, where the native controls themselves are not drawn)
    for (size_t i = 0; i < a.fields.size(); i++) {
        FillRound(g, a.fields[i].r, S(8), kCard);
        StrokeRound(g, a.fields[i].r, S(8), kFieldBorder, 1.0f);
    }
    for (size_t i = 0; i < a.buttons.size(); i++) {
        DrawButton(g, a.buttons[i], a.buttons[i].id == a.hotButton);
    }
}

void Paint(HWND hwnd) {
    App& a = A();
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(hwnd, &ps);
    RECT rc;
    GetClientRect(hwnd, &rc);
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) { EndPaint(hwnd, &ps); return; }
    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, w, h);
    HGDIOBJ old = SelectObject(memDC, bmp);
    {
        Graphics g(memDC);
        SetTextQuality(g);
        a.width = w;
        a.height = h;
        DrawFrame(g);
        DrawContent(g);
    }
    BitBlt(hdc, 0, 0, w, h, memDC, 0, 0, SRCCOPY);
    SelectObject(memDC, old);
    DeleteObject(bmp);
    DeleteDC(memDC);
    EndPaint(hwnd, &ps);
}

// ---------------- message loop / window ----------------
static void CreateFonts() {
    App& a = A();
    float base = 9.0f * (float)a.scale;
    a.fBody = new Font(L"Tahoma", base, FontStyleRegular, UnitPoint);
    a.fSmall = new Font(L"Tahoma", base * 0.9f, FontStyleRegular, UnitPoint);
    a.fBold = new Font(L"Tahoma", base, FontStyleBold, UnitPoint);
    a.fTab = new Font(L"Tahoma", base, FontStyleBold, UnitPoint);
    a.fTitle = new Font(L"Tahoma", base * 1.55f, FontStyleBold, UnitPoint);
    a.fNum = new Font(L"Tahoma", base * 1.7f, FontStyleBold, UnitPoint);
    a.fHuge = new Font(L"Tahoma", base * 2.0f, FontStyleBold, UnitPoint);
    LOGFONTW lf;
    ZeroMemory(&lf, sizeof(lf));
    lf.lfHeight = -(LONG)(base * a.dpi / 72.0);
    lf.lfWeight = FW_NORMAL;
    lstrcpyW(lf.lfFaceName, L"Tahoma");
    g_uiFont = CreateFontIndirectW(&lf);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

bool Start(HINSTANCE inst, const wstring& dataFolder, bool showWindow) {
    App& a = A();
    a.inst = inst;
    a.dataFolder = dataFolder;

    GdiplusStartupInput gsi;
    if (GdiplusStartup(&g_gdiplusToken, &gsi, nullptr) != Ok) return false;

    HDC screen = GetDC(nullptr);
    a.dpi = GetDeviceCaps(screen, LOGPIXELSY);
    ReleaseDC(nullptr, screen);
    if (a.dpi <= 0) a.dpi = 96;
    a.scale = (double)a.dpi / 96.0;
    CreateFonts();

    a.homeDate = TodayIso();
    a.formDate = TodayIso();
    a.repDate = TodayIso();
    a.formShift.clear();
    a.formStatus = kStatusDone;
    a.formType = kTypePreventive;
    a.logFrom = TodayIso().substr(0, 7) + L"-01";
    a.logTo = TodayIso();

    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.hIcon = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(IDI_APPICON), IMAGE_ICON, S(32), S(32), LR_DEFAULTCOLOR);
    wc.hIconSm = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(IDI_APPICON), IMAGE_ICON, S(16), S(16), LR_DEFAULTCOLOR);
    wc.lpszClassName = L"WorkLogNativeMain";
    if (!RegisterClassExW(&wc)) return false;

    int w = S(1280), h = S(820);
    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    if (w > sw - S(40)) w = sw - S(40);
    if (h > sh - S(60)) h = sh - S(60);
    if (w < S(900)) w = S(900);
    if (h < S(620)) h = S(620);

    a.hwnd = CreateWindowExW(0, L"WorkLogNativeMain", L"سجل الأعمال اليومية — محطة أبوقير الجديدة · إدارة GIS",
                             WS_OVERLAPPEDWINDOW, (sw - w) / 2, (sh - h) / 2, w, h,
                             nullptr, nullptr, inst, nullptr);
    if (!a.hwnd) return false;
    // starts maximized (not full screen): the taskbar stays visible and the
    // minimize / maximize / close buttons keep working
    if (showWindow) { ShowWindow(a.hwnd, SW_SHOWMAXIMIZED); UpdateWindow(a.hwnd); }
    return true;
}

int RunMessageLoop() {
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return (int)msg.wParam;
}

void Shutdown() {
    DestroyFields();
    App& a = A();
    delete a.fBody; delete a.fSmall; delete a.fBold; delete a.fTitle;
    delete a.fNum; delete a.fTab; delete a.fHuge;
    a.fBody = a.fSmall = a.fBold = a.fTitle = a.fNum = a.fTab = a.fHuge = nullptr;
    if (g_uiFont) { DeleteObject(g_uiFont); g_uiFont = nullptr; }
    a.db.Close();
    if (g_gdiplusToken) { GdiplusShutdown(g_gdiplusToken); g_gdiplusToken = 0; }
}

static int GetEncoderClsid(const WCHAR* format, CLSID* pClsid);

// ---------------- window capture (proves the title bar icon) ----------------
void PumpFor(int ms) {
    DWORD until = GetTickCount() + (DWORD)ms;
    MSG m;
    while (GetTickCount() < until) {
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
        Sleep(10);
    }
}

HFONT GetUiFont() { return g_uiFont; }

bool CaptureWindowTo(HWND hwnd, const wstring& path) {
    if (!hwnd) return false;
    RECT rc;
    GetWindowRect(hwnd, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return false;
    HDC hdc = GetWindowDC(hwnd);
    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, w, h);
    HGDIOBJ old = SelectObject(mem, bmp);
    BOOL ok = PrintWindow(hwnd, mem, 2);
    if (!ok) ok = PrintWindow(hwnd, mem, 0);
    SelectObject(mem, old);
    Bitmap* gbmp = Bitmap::FromHBITMAP(bmp, nullptr);
    CLSID pngClsid;
    bool saved = false;
    if (gbmp && GetEncoderClsid(L"image/png", &pngClsid) >= 0) {
        saved = (gbmp->Save(path.c_str(), &pngClsid, nullptr) == Ok);
    }
    delete gbmp;
    DeleteObject(bmp);
    DeleteDC(mem);
    ReleaseDC(hwnd, hdc);
    return ok && saved;
}

bool CaptureWindow(const wstring& path) {
    App& a = A();
    if (!a.hwnd) return false;
    RECT rc;
    GetWindowRect(a.hwnd, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return false;
    HDC hdc = GetWindowDC(a.hwnd);
    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, w, h);
    HGDIOBJ old = SelectObject(mem, bmp);
    BOOL ok = PrintWindow(a.hwnd, mem, 2);   // 2 = PW_RENDERFULLCONTENT (child fields too)
    if (!ok) ok = PrintWindow(a.hwnd, mem, 0);
    SelectObject(mem, old);
    Bitmap* gbmp = Bitmap::FromHBITMAP(bmp, nullptr);
    CLSID pngClsid;
    bool saved = false;
    if (gbmp && GetEncoderClsid(L"image/png", &pngClsid) >= 0) {
        saved = (gbmp->Save(path.c_str(), &pngClsid, nullptr) == Ok);
    }
    delete gbmp;
    DeleteObject(bmp);
    DeleteDC(mem);
    ReleaseDC(a.hwnd, hdc);
    return ok && saved;
}

// ---------------- screenshots (used by CI smoke test) ----------------
static int GetEncoderClsid(const WCHAR* format, CLSID* pClsid) {
    UINT num = 0, size = 0;
    GetImageEncodersSize(&num, &size);
    if (size == 0) return -1;
    ImageCodecInfo* pInfo = (ImageCodecInfo*)malloc(size);
    if (!pInfo) return -1;
    GetImageEncoders(num, size, pInfo);
    int res = -1;
    for (UINT i = 0; i < num; i++) {
        if (wcscmp(pInfo[i].MimeType, format) == 0) { *pClsid = pInfo[i].Clsid; res = (int)i; break; }
    }
    free(pInfo);
    return res;
}

// Render whatever screen is current into a PNG at the reference size.
void RenderScreenToPng(const wstring& path) {
    App& a = A();
    CLSID pngClsid;
    if (GetEncoderClsid(L"image/png", &pngClsid) < 0) return;
    int w = g_shotW > 0 ? g_shotW : S(1280), h = g_shotH > 0 ? g_shotH : S(820);
    a.width = w;
    a.height = h;
    // lay the screen out for the size being captured: without this the shot was
    // just the window's own layout cropped to another size
    ComputeFrame();
    LayoutScreen(a.screen);
    Bitmap bmp(w, h, PixelFormat32bppARGB);
    {
        Graphics g(&bmp);
        SetTextQuality(g);
        DrawFrame(g);
        DrawContent(g);
    }
    bmp.Save(path.c_str(), &pngClsid, nullptr);
}

void SaveScreenshots(const wstring& folder) {
    App& a = A();
    EnsureFolder(folder);
    for (int i = 0; i < SC_COUNT; i++) {
        Navigate(i);
        if (i == SC_LOG && a.logSel < 0 && !a.logRows.empty()) {
            a.logSel = 0;
            LayoutScreen(SC_LOG);
        }
        if (i == SC_HOME && a.homeSel < 0 && !a.homeOrders.empty()) {
            a.homeSel = 0;
            LayoutScreen(SC_HOME);
        }
        RenderScreenToPng(JoinPath(folder, Fmt(L"screen-%d.png", i + 1)));
    }
}

// ---------------- navigation / commands ----------------
void SetStatus(const wstring& msg) {
    A().statusMsg = msg;
    InvalidateRect(A().hwnd, nullptr, FALSE);
}

void Navigate(int screen) {
    App& a = A();
    a.screen = screen;
    a.statusMsg.clear();
    ClearWidgets();
    ReloadCurrent();
    LayoutScreen(screen);
    if (a.hwnd) InvalidateRect(a.hwnd, nullptr, FALSE);
}

// a form the user has not written anything into yet (only the date may be set)
static bool FormIsBlank() {
    App& a = A();
    if (!a.formDesc.empty() || !a.formStop.empty()) return false;
    if (!a.formExecutors.empty() || !a.formPhotos.empty()) return false;
    if (!a.formHours.empty() && a.formHours != L"0") return false;
    return true;
}

void ReloadCurrent() {
    App& a = A();
    LoadAllLists();
    switch (a.screen) {
    case SC_HOME: LoadHome(); break;
    case SC_NEW:
        // opening the tab by hand starts a new work on today; a form opened from
        // «تسجيل عمل»، «تعديل» أو «عمل جديد» keeps what it holds (formKeep),
        // and a draft the user has already written into is never wiped
        if (!a.formKeep && (!a.formId.empty() || FormIsBlank())) StartBlankOrder();
        a.formKeep = false;
        break;
    case SC_LOG: LoadLog(); break;
    case SC_EQUIPMENT: LoadEquipmentList(); break;
    case SC_SETTINGS: LoadSettings(); break;
    case SC_REPORTS: LoadReports(); break;
    default: break;
    }
}

// ---------------- file dialogs / message boxes ----------------
bool SaveFileDialog(HWND owner, const wstring& title, const wstring& defaultName,
                    const wchar_t* filter, wstring& outPath) {
    if (A().testMode) { outPath.clear(); return false; }
    wchar_t buf[MAX_PATH * 2];
    lstrcpynW(buf, defaultName.c_str(), MAX_PATH * 2);
    OPENFILENAMEW ofn;
    ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = filter;
    ofn.lpstrFile = buf;
    ofn.nMaxFile = MAX_PATH * 2;
    ofn.lpstrTitle = title.c_str();
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
    ofn.lpstrDefExt = L"";
    if (!GetSaveFileNameW(&ofn)) return false;
    outPath = buf;
    return true;
}

bool OpenFileDialog(HWND owner, const wstring& title, const wchar_t* filter, wstring& outPath) {
    if (A().testMode) { outPath.clear(); return false; }
    wchar_t buf[MAX_PATH * 2];
    buf[0] = 0;
    OPENFILENAMEW ofn;
    ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = filter;
    ofn.lpstrFile = buf;
    ofn.nMaxFile = MAX_PATH * 2;
    ofn.lpstrTitle = title.c_str();
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (!GetOpenFileNameW(&ofn)) return false;
    outPath = buf;
    return true;
}

void InfoBox(const wstring& text) {
    if (A().testMode) { A().testLastMessage = text; return; }
    MessageBoxW(A().hwnd, text.c_str(), L"سجل الأعمال اليومية", MB_OK | MB_ICONINFORMATION);
}

void ErrorBox(const wstring& text) {
    if (A().testMode) { A().testLastMessage = text; return; }
    MessageBoxW(A().hwnd, text.c_str(), L"سجل الأعمال اليومية", MB_OK | MB_ICONERROR);
}

bool AskBox(const wstring& text) {
    if (A().testMode) { A().testLastMessage = text; return true; }
    return MessageBoxW(A().hwnd, text.c_str(), L"تأكيد", MB_YESNO | MB_ICONQUESTION) == IDYES;
}

void SetTestMode(bool on) { A().testMode = on; }
void SetTestDropdownIndex(int idx) { A().testDropdownIndex = idx; }
void SetTestInput(const wstring& v) { A().testInputValue = v; }

// ---------------- window procedure ----------------
// The native EDIT controls must follow the theme: without this they are painted
// with the default white system colours inside the dark window.
static COLORREF ToColorRef(const Color& c) { return RGB(c.GetR(), c.GetG(), c.GetB()); }

static HBRUSH FieldBrush() {
    static HBRUSH brush = nullptr;
    static COLORREF made = 0xFFFFFFFF;
    COLORREF want = ToColorRef(kCard);
    if (!brush || made != want) {
        if (brush) DeleteObject(brush);
        brush = CreateSolidBrush(want);
        made = want;
    }
    return brush;
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    App& a = A();
    switch (msg) {
    case WM_CREATE: {
        a.hwnd = hwnd;
        HICON icoBig = (HICON)LoadImageW(a.inst, MAKEINTRESOURCEW(IDI_APPICON), IMAGE_ICON, S(32), S(32), LR_DEFAULTCOLOR);
        HICON icoSmall = (HICON)LoadImageW(a.inst, MAKEINTRESOURCEW(IDI_APPICON), IMAGE_ICON, S(16), S(16), LR_DEFAULTCOLOR);
        if (icoBig) SendMessageW(hwnd, WM_SETICON, ICON_BIG, (LPARAM)icoBig);
        if (icoSmall) SendMessageW(hwnd, WM_SETICON, ICON_SMALL, (LPARAM)icoSmall);
        Navigate(SC_HOME);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORSTATIC: {
        HDC hdc = (HDC)wp;
        SetTextColor(hdc, ToColorRef(kText));
        SetBkColor(hdc, ToColorRef(kCard));
        return (LRESULT)FieldBrush();
    }
    case WM_PAINT:
        Paint(hwnd);
        return 0;
    case WM_SIZE:
        if (wp != SIZE_MINIMIZED) {
            a.width = LOWORD(lp);
            a.height = HIWORD(lp);
            ComputeFrame();
            LayoutScreen(a.screen);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_GETMINMAXINFO: {
        MINMAXINFO* mmi = (MINMAXINFO*)lp;
        mmi->ptMinTrackSize.x = S(980);
        mmi->ptMinTrackSize.y = S(680);
        return 0;
    }
    case WM_MOUSEMOVE: {
        int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
        TRACKMOUSEEVENT tme;
        tme.cbSize = sizeof(tme);
        tme.dwFlags = TME_LEAVE;
        tme.hwndTrack = hwnd;
        TrackMouseEvent(&tme);
        OnMouseMove(x, y);
        return 0;
    }
    case WM_MOUSELEAVE:
        OnMouseMove(-1, -1);
        return 0;
    case WM_LBUTTONDOWN: {
        int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
        ComputeFrame();
        OnClick(x, y, false);
        return 0;
    }
    case WM_LBUTTONDBLCLK: {
        int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
        OnDoubleClick(x, y);
        return 0;
    }
    case WM_MOUSEWHEEL: {
        OnWheel(GET_WHEEL_DELTA_WPARAM(wp));
        return 0;
    }
    case WM_KEYDOWN: {
        // Delete removes the row picked in the daily sheet or in the log
        if (wp == VK_DELETE) {
            if (a.screen == SC_LOG) { ActDeleteSelectedOrder(); return 0; }
            if (a.screen == SC_HOME) { ActDeleteSelectedHomeOrder(); return 0; }
        }
        break;
    }
    case WM_COMMAND: {
        int id = LOWORD(wp);
        int code = HIWORD(wp);
        if (code == EN_CHANGE) {
            // keep stored value in sync
            wstring v = FieldValue(id);
            for (size_t i = 0; i < a.fields.size(); i++) if (a.fields[i].id == id) a.fields[i].value = v;
            OnFieldChanged(id);
            return 0;
        }
        if (code == 0) { RunCommand(id); return 0; }
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace ui
