#pragma once
#include "app.h"

// All UI colours live here: «تنسيق 7» — light page, white cards, dark navy header
// and tabs, blue active tab. One place, no colours anywhere else in the code.
struct Theme {
    const wchar_t* id;
    const wchar_t* label;

    Gdiplus::Color bg;          // خلفية الصفحة
    Gdiplus::Color card;        // الكروت
    Gdiplus::Color text;        // النص
    Gdiplus::Color muted;
    Gdiplus::Color primary;     // التاب النشط / الأكسنت
    Gdiplus::Color primaryHover;
    Gdiplus::Color border;
    Gdiplus::Color fieldBorder;
    Gdiplus::Color rowSep;
    Gdiplus::Color hover;
    Gdiplus::Color sel;
    Gdiplus::Color altRow;

    Gdiplus::Color headerBg;    // الهيدر وشريط المنيو/التابات
    Gdiplus::Color headerText;
    Gdiplus::Color headerSub;
    Gdiplus::Color tableHeadBg;
    Gdiplus::Color tableHeadText;
    Gdiplus::Color statusText;

    Gdiplus::Color disabledBg;
    Gdiplus::Color disabledText;
    Gdiplus::Color green;
    Gdiplus::Color red;
    Gdiplus::Color hintBg;
    Gdiplus::Color hintText;
    Gdiplus::Color ghostHover;
    Gdiplus::Color dangerSoftBg;
    Gdiplus::Color dangerSoftBorder;

    Gdiplus::Color bPresentBg, bPresentFg;
    Gdiplus::Color bAbsentBg, bAbsentFg;
    Gdiplus::Color bLeaveBg, bLeaveFg;
    Gdiplus::Color bPermBg, bPermFg;
    Gdiplus::Color bMissionBg, bMissionFg;
    Gdiplus::Color bHolidayBg, bHolidayFg;
    Gdiplus::Color bDefaultBg, bDefaultFg;
};

#define TH_CLR(r, g, b) Gdiplus::Color(255, (BYTE)(r), (BYTE)(g), (BYTE)(b))

// ---- «تنسيق 7» ----
static const Theme kThemeFormat7 = {
    L"format7", L"تنسيق 7",
    TH_CLR(0xF5, 0xF7, 0xFA),   // bg
    TH_CLR(0xFF, 0xFF, 0xFF),   // card
    TH_CLR(0x1F, 0x29, 0x37),   // text
    TH_CLR(0x5B, 0x67, 0x77),   // muted
    TH_CLR(0x25, 0x63, 0xEB),   // primary
    TH_CLR(0x1D, 0x4E, 0xD8),   // primaryHover
    TH_CLR(0xDD, 0xE3, 0xEC),   // border
    TH_CLR(0xC9, 0xD3, 0xE0),   // fieldBorder
    TH_CLR(0xEC, 0xF0, 0xF5),   // rowSep
    TH_CLR(0xEF, 0xF4, 0xFB),   // hover
    TH_CLR(0xE3, 0xEC, 0xFD),   // sel
    TH_CLR(0xFA, 0xFB, 0xFD),   // altRow
    TH_CLR(0x17, 0x23, 0x3A),   // headerBg
    TH_CLR(0xBC, 0xC9, 0xDA),   // headerText
    TH_CLR(0x8A, 0x9A, 0xB0),   // headerSub
    TH_CLR(0xEE, 0xF2, 0xF7),   // tableHeadBg
    TH_CLR(0x1F, 0x29, 0x37),   // tableHeadText
    TH_CLR(0x5B, 0x67, 0x77),   // statusText
    TH_CLR(0xE5, 0xE9, 0xEF),   // disabledBg
    TH_CLR(0x9A, 0xA5, 0xB1),   // disabledText
    TH_CLR(0x15, 0x80, 0x3D),   // green
    TH_CLR(0xB4, 0x23, 0x18),   // red
    TH_CLR(0xFF, 0xF6, 0xE5),   // hintBg
    TH_CLR(0x92, 0x40, 0x0E),   // hintText
    TH_CLR(0xE8, 0xEE, 0xF7),   // ghostHover
    TH_CLR(0xFD, 0xEC, 0xEC),   // dangerSoftBg
    TH_CLR(0xF3, 0xC0, 0xBC),   // dangerSoftBorder
    // status badges: light background + dark text (readable from a desk distance)
    TH_CLR(0xE6, 0xF6, 0xEC), TH_CLR(0x0F, 0x6B, 0x33),   // مكتمل
    TH_CLR(0xFD, 0xEC, 0xEC), TH_CLR(0xA3, 0x1D, 0x14),   // متوقف
    TH_CLR(0xE8, 0xF0, 0xFE), TH_CLR(0x1D, 0x4E, 0xD8),   // جارٍ
    TH_CLR(0xF3, 0xEE, 0xFE), TH_CLR(0x5B, 0x21, 0xB6),   // تعديل
    TH_CLR(0xFF, 0xF7, 0xE6), TH_CLR(0x92, 0x40, 0x0E),   // طوارئ
    TH_CLR(0xEC, 0xEF, 0xF4), TH_CLR(0x47, 0x55, 0x69),   // عطلة
    TH_CLR(0xEC, 0xEF, 0xF4), TH_CLR(0x47, 0x55, 0x69)    // default
};

static const Theme* kThemes[1] = { &kThemeFormat7 };
static const int kThemeCount = 1;

#ifndef WL_THEME_DEFAULT
#define WL_THEME_DEFAULT 0
#endif

namespace ui {

extern const Theme* T;
extern Gdiplus::Color kBg, kCard, kText, kMuted, kPrimary, kPrimaryHover, kBorder, kFieldBorder;
extern Gdiplus::Color kRowSep, kHover, kSel, kAltRow, kHeaderBg, kHeaderText, kHeaderSub;
extern Gdiplus::Color kTableHeadBg, kTableHeadText, kStatusText, kDisabledBg, kDisabledText;
extern Gdiplus::Color kGreen, kRed, kHintBg, kHintText, kGhostHover, kDangerSoftBg, kDangerSoftBorder;

void ApplyTheme(int index);
int ThemeIndexFromName(const wstring& name);
wstring ThemeName(int index);

}  // namespace ui
