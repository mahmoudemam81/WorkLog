#include "ui.h"

using namespace Gdiplus;

namespace ui {

// ---------------- shared layout state ----------------
namespace {
Rect g_content;
Rect g_homeDate, g_homeCards[4], g_homeTable;
Rect g_newCard, g_newRows[6], g_newDesc, g_newStop, g_newPhotos;
Rect g_logTable, g_logFromRect, g_logToRect;
Rect g_eqPicker, g_eqCard, g_eqStats[3], g_eqTable;
Rect g_setEquipTable, g_setExecTable, g_setShiftTable;
Rect g_repTable;

Table g_eqTableObj, g_setEquipObj, g_setExecObj, g_setShiftObj, g_repObj;
}  // namespace

static void RowBg(Graphics& g, const Table& t, int row, bool sel, bool hover) {
    Rect r = t.RowRect(row);
    if (sel) FillRect(g, r, kSel);
    else if (hover) FillRect(g, r, kHover);
    else if ((row % 2) == 1) FillRect(g, r, kAltRow);
    FillRect(g, Rect(r.x + S(10), r.bottom() - S(1), r.w - S(20), S(1)), kRowSep);
}

static Rect ContentArea() {
    App& a = A();
    int top = S(64) + S(46);
    int bottom = a.height - S(28);
    int pad = S(20);
    return Rect(pad, top + S(16), a.width - pad * 2, bottom - top - S(24));
}

static void DrawLabel(Graphics& g, const wstring& text, const Rect& r) {
    DrawStr(g, text, r, A().fSmall, kMuted, AL_RIGHT);
}

static void DrawCardFrame(Graphics& g, const Rect& r) {
    FillRound(g, r, S(10), kCard);
    StrokeRound(g, r, S(10), kBorder, 1.0f);
}

static void DrawStatCard(Graphics& g, const Rect& r, const wstring& title, const wstring& value,
                         const Color& accent) {
    DrawCardFrame(g, r);
    FillRect(g, Rect(r.x + r.w - S(4), r.y + S(10), S(4), r.h - S(20)), accent);
    DrawStr(g, title, Rect(r.x + S(16), r.y + S(10), r.w - S(32), S(20)), A().fSmall, kMuted, AL_RIGHT);
    Gdiplus::Font* f = (value.size() > 8) ? A().fTitle : A().fHuge;   // dates fit, numbers stay big
    DrawStr(g, value, Rect(r.x + S(16), r.y + S(30), r.w - S(32), r.h - S(38)), f, kText, AL_RIGHT);
}

static wstring ExecutorsText(Db& db, const wstring& orderId) {
    vector<wstring> ids, names;
    wstring err;
    if (!db.OrderExecutors(orderId, ids, names, err)) return wstring();
    wstring out;
    for (size_t i = 0; i < names.size(); i++) {
        if (i) out += L"، ";
        out += names[i];
    }
    return out;
}

// The executors field shows the chosen names, not just a count.
static wstring ExecutorsLabel() {
    App& a = A();
    if (a.formExecutors.empty()) return L"المنفذين";
    wstring names;
    for (size_t i = 0; i < a.formExecutors.size(); i++) {
        for (size_t k = 0; k < a.executors.size(); k++) {
            if (a.executors[k].id == a.formExecutors[i]) {
                if (!names.empty()) names += L"، ";
                names += a.executors[k].name;
                break;
            }
        }
    }
    if (names.empty()) return L"المنفذين";
    if (a.formExecutors.size() > 1) names += L" (" + FormatInt((int)a.formExecutors.size()) + L")";
    return names;
}

// ---------------- layout ----------------
void LayoutScreen(int screen) {
    App& a = A();
    ClearWidgets();
    Rect c = ContentArea();
    g_content = c;
    int gap = S(10);
    int bh = S(36);

    switch (screen) {
    case SC_HOME: {
        int y = c.y;
        // file actions get their own row: sharing one row with the date and the
        // day actions made «حذف» sit on «لا يوجد أعمال» on a narrow window
        AddButton(ID_HOME_CSV, Rect(c.x, y, S(110), bh), L"تصدير Excel", 3);
        AddButton(ID_HOME_PRINT, Rect(c.x + S(110) + gap, y, S(90), bh), L"طباعة", 3);
        AddButton(ID_HOME_PDF, Rect(c.x + S(110) + gap * 2 + S(90), y, S(110), bh), L"حفظ PDF", 0);
        AddButton(ID_HOME_DELETE, Rect(c.x + S(110) + gap * 3 + S(90) + S(110), y, S(90), bh), L"حذف", 2);

        int y2 = y + bh + gap;
        AddButton(ID_HOME_PREV, Rect(c.right() - S(34), y2, S(34), bh), L"›", 1);
        AddButton(ID_HOME_DATE, Rect(c.right() - S(34) - gap - S(240), y2, S(240), bh),
                  ArabicLongDate(a.homeDate), 5);
        AddButton(ID_HOME_NEXT, Rect(c.right() - S(34) - gap - S(240) - gap - S(34), y2, S(34), bh), L"‹", 1);
        int x = c.right() - S(34) - gap - S(240) - gap - S(34);
        AddButton(ID_HOME_TODAY, Rect(x - gap - S(80), y2, S(80), bh), L"اليوم", 3);
        int x2 = x - gap - S(80);
        AddButton(ID_HOME_NEW, Rect(x2 - gap - S(130), y2, S(130), bh), L"تسجيل عمل", 0);
        AddButton(ID_HOME_NOWORK, Rect(x2 - gap - S(130) - gap - S(130), y2, S(130), bh), L"لا يوجد أعمال", 1);

        int cy = y2 + bh + gap;
        int cardW = (c.w - gap * 3) / 4;
        for (int i = 0; i < 4; i++) {
            g_homeCards[i] = Rect(c.x + c.w - (cardW + gap) * (i + 1) + gap, cy, cardW, S(84));
        }
        g_homeTable = Rect(c.x, cy + S(84) + gap, c.w, c.bottom() - (cy + S(84) + gap));
        vector<Column> cols;
        cols.push_back(Column(L"رقم العمل", 100, AL_CENTER));
        cols.push_back(Column(L"المعدة", 220, AL_RIGHT));
        cols.push_back(Column(L"نوع العمل", 110, AL_CENTER));
        cols.push_back(Column(L"الحالة", 110, AL_CENTER));
        cols.push_back(Column(L"الوردية", 95, AL_CENTER));
        cols.push_back(Column(L"المنفذين", 175, AL_RIGHT));
        cols.push_back(Column(L"المدة", 75, AL_CENTER));
        cols.push_back(Column(L"الوصف", 250, AL_RIGHT));
        a.table.Set(g_homeTable, cols, S(38), S(36));
        a.table.rowCount = (int)a.homeOrders.size();
        a.table.sel = a.homeSel;
        break;
    }
    case SC_NEW: {
        int y = c.y;
        int cardH = c.h;
        g_newCard = Rect(c.x, y, c.w, cardH);
        int inner = g_newCard.x + S(20);
        int innerW = g_newCard.w - S(40);
        int rowH = S(54);
        int top = g_newCard.y + S(60);
        int colW = (innerW - S(24)) / 2;
        int rightCol = inner;
        int leftCol = inner + colW + S(24);

        // right column
        g_newRows[0] = Rect(rightCol, top, colW, rowH);
        AddButton(ID_NEW_DATE, Rect(g_newRows[0].x, g_newRows[0].y + S(18), colW, bh),
                  ArabicLongDate(a.formDate), 5);
        g_newRows[1] = Rect(rightCol, top + rowH, colW, rowH);
        AddButton(ID_NEW_SHIFT, Rect(g_newRows[1].x, g_newRows[1].y + S(18), colW, bh),
                  DropdownLabel(ID_NEW_SHIFT), 4);
        g_newRows[2] = Rect(rightCol, top + rowH * 2, colW, rowH);
        AddButton(ID_NEW_STATUS, Rect(g_newRows[2].x, g_newRows[2].y + S(18), colW, bh),
                  DropdownLabel(ID_NEW_STATUS), 4);
        g_newRows[3] = Rect(rightCol, top + rowH * 3, colW, rowH);
        AddField(ID_NEW_HOURS, Rect(g_newRows[3].x, g_newRows[3].y + S(18), S(120), bh), a.formHours);

        // left column
        g_newRows[4] = Rect(leftCol, top, colW, rowH);
        AddButton(ID_NEW_EQUIP, Rect(g_newRows[4].x, g_newRows[4].y + S(18), colW, bh),
                  DropdownLabel(ID_NEW_EQUIP), 4);
        g_newRows[5] = Rect(leftCol, top + rowH, colW, rowH);
        AddButton(ID_NEW_TYPE, Rect(g_newRows[5].x, g_newRows[5].y + S(18), colW, bh),
                  DropdownLabel(ID_NEW_TYPE), 4);
        Rect execRow(leftCol, top + rowH * 2, colW, rowH);
        AddButton(ID_NEW_EXEC, Rect(execRow.x, execRow.y + S(18), colW, bh), ExecutorsLabel(), 4);
        Rect photoRow(leftCol, top + rowH * 3, colW, rowH);
        AddButton(ID_NEW_PHOTOS, Rect(photoRow.x, photoRow.y + S(18), colW, bh),
                  L"مرفقات صور (" + FormatInt((int)a.formPhotos.size()) + L"/6)", 1);

        // the description wraps over three lines and the stop reason over two
        int dy = top + rowH * 4 + S(8);
        g_newDesc = Rect(inner, dy, innerW, S(18) + S(66));
        AddField(ID_NEW_DESC, Rect(g_newDesc.x, g_newDesc.y + S(18), innerW, S(66)), a.formDesc,
                 false, true);
        int sy = dy + g_newDesc.h + S(8);
        g_newStop = Rect(inner, sy, innerW, S(18) + S(46));
        AddField(ID_NEW_STOP, Rect(g_newStop.x, g_newStop.y + S(18), innerW, S(46)), a.formStop,
                 false, true);

        int by = sy + g_newStop.h + S(12);
        AddButton(ID_NEW_SAVE, Rect(c.x + c.w - S(170), by, S(170), S(42)), L"حفظ العمل", 0);
        AddButton(ID_NEW_CLEAR, Rect(c.x + c.w - S(170) - gap - S(140), by, S(140), S(42)), L"عمل جديد", 1);
        break;
    }
    case SC_LOG: {
        int y = c.y;
        // the file buttons own the left edge; the four filters share what is left,
        // so the last filter can never sit on top of «تصدير CSV» or «طباعة»
        int leftW = S(110) + gap + S(90) + gap + S(110) + gap;
        int w1 = (c.w - leftW - gap * 3) / 4;
        if (w1 < S(120)) w1 = S(120);
        AddButton(ID_LOG_FROM, Rect(c.right() - w1, y + S(20), w1, bh), ArabicLongDate(a.logFrom), 5);
        AddButton(ID_LOG_TO, Rect(c.right() - w1 * 2 - gap, y + S(20), w1, bh), ArabicLongDate(a.logTo), 5);
        g_logFromRect = Rect(c.right() - w1, y + S(20), w1, bh);
        g_logToRect = Rect(c.right() - w1 * 2 - gap, y + S(20), w1, bh);
        AddButton(ID_LOG_EQUIP, Rect(c.right() - w1 * 3 - gap * 2, y + S(20), w1, bh),
                  DropdownLabel(ID_LOG_EQUIP), 4);
        AddButton(ID_LOG_TYPE, Rect(c.right() - w1 * 4 - gap * 3, y + S(20), w1, bh),
                  DropdownLabel(ID_LOG_TYPE), 4);
        int y2 = y + S(60);
        AddButton(ID_LOG_STATUS, Rect(c.right() - w1, y2, w1, bh), DropdownLabel(ID_LOG_STATUS), 4);
        AddButton(ID_LOG_EXEC, Rect(c.right() - w1 * 2 - gap, y2, w1, bh), DropdownLabel(ID_LOG_EXEC), 4);
        AddButton(ID_LOG_TRASH, Rect(c.x, y2, S(130), bh), a.logTrash ? L"عرض السجل" : L"المحذوفات", 3);
        AddButton(ID_LOG_EDIT, Rect(c.x + S(130) + gap, y2, S(90), bh), L"تعديل", 1);
        if (a.logTrash) {
            AddButton(ID_LOG_RESTORE, Rect(c.x + S(130) + gap * 2 + S(90), y2, S(110), bh), L"استرجاع", 0);
        } else {
            AddButton(ID_LOG_DELETE, Rect(c.x + S(130) + gap * 2 + S(90), y2, S(90), bh), L"حذف", 2);
        }
        AddButton(ID_LOG_CSV, Rect(c.x, y + S(20), S(110), bh), L"تصدير Excel", 3);
        AddButton(ID_LOG_PRINT, Rect(c.x + S(110) + gap, y + S(20), S(90), bh), L"طباعة", 3);
        AddButton(ID_LOG_PDF, Rect(c.x + S(110) + gap * 2 + S(90), y + S(20), S(110), bh), L"حفظ PDF", 0);

        // the search box gets its own row: as a real EDIT window it used to sit on
        // top of «المحذوفات» / «تعديل» / «حذف» and swallow their clicks
        int y3 = y2 + bh + gap;
        AddField(ID_LOG_SEARCH, Rect(c.right() - S(420), y3, S(420), bh), a.logSearch);

        int ty = y3 + bh + gap;
        int pagerH = S(40);
        g_logTable = Rect(c.x, ty, c.w, c.bottom() - ty - pagerH);
        vector<Column> cols;
        cols.push_back(Column(L"رقم العمل", 100, AL_CENTER));
        cols.push_back(Column(L"التاريخ", 190, AL_CENTER));
        cols.push_back(Column(L"المعدة", 230, AL_RIGHT));
        cols.push_back(Column(L"نوع العمل", 110, AL_CENTER));
        cols.push_back(Column(L"الحالة", 110, AL_CENTER));
        cols.push_back(Column(L"الوردية", 100, AL_CENTER));
        cols.push_back(Column(L"المنفذين", 190, AL_RIGHT));
        cols.push_back(Column(L"المدة", 80, AL_CENTER));
        a.table.Set(g_logTable, cols, S(38), S(34));
        a.table.rowCount = (int)a.logRows.size();
        a.table.sel = a.logSel;
        AddButton(ID_LOG_PREV, Rect(c.right() - S(34), c.bottom() - pagerH + S(4), S(34), S(32)), L"›", 1);
        AddButton(ID_LOG_NEXT, Rect(c.right() - S(34) - gap - S(34), c.bottom() - pagerH + S(4), S(34), S(32)), L"‹", 1);
        break;
    }
    case SC_EQUIPMENT: {
        int y = c.y;
        AddButton(ID_EQ_PICK, Rect(c.right() - S(320), y, S(320), bh), DropdownLabel(ID_EQ_PICK), 4);
        int cardTop = y + bh + gap;
        g_eqCard = Rect(c.x, cardTop, c.w, S(150));
        int statW = (c.w - gap * 2) / 3;
        for (int i = 0; i < 3; i++) {
            g_eqStats[i] = Rect(c.x + c.w - (statW + gap) * (i + 1) + gap, cardTop + S(150) + gap, statW, S(84));
        }
        int histTop = cardTop + S(150) + gap + S(84) + gap;
        g_eqTable = Rect(c.x, histTop, c.w, c.bottom() - histTop);
        vector<Column> cols;
        cols.push_back(Column(L"التاريخ", 200, AL_CENTER));
        cols.push_back(Column(L"رقم العمل", 110, AL_CENTER));
        cols.push_back(Column(L"نوع العمل", 120, AL_CENTER));
        cols.push_back(Column(L"الحالة", 120, AL_CENTER));
        cols.push_back(Column(L"المنفذين", 240, AL_RIGHT));
        cols.push_back(Column(L"المدة", 90, AL_CENTER));
        cols.push_back(Column(L"الوصف", 330, AL_RIGHT));
        a.table.Set(g_eqTable, cols, S(38), S(34));
        a.table.rowCount = (int)a.eqHistory.size();
        break;
    }
    case SC_SETTINGS: {
        int y = c.y;
        int thirdW = (c.w - gap * 2) / 3;
        int cardH = c.bottom() - y - S(96);
        Rect eqRect(c.x + c.w - thirdW, y, thirdW, cardH);
        Rect exRect(c.x + c.w - thirdW * 2 - gap, y, thirdW, cardH);
        Rect shRect(c.x, y, thirdW, cardH);
        int listH = cardH - S(40) - S(50);
        g_setEquipTable = Rect(eqRect.x, eqRect.y + S(40), eqRect.w, listH);
        g_setExecTable = Rect(exRect.x, exRect.y + S(40), exRect.w, listH);
        g_setShiftTable = Rect(shRect.x, shRect.y + S(40), shRect.w, listH);

        vector<Column> eqCols;
        eqCols.push_back(Column(L"الكود", 80, AL_CENTER));
        eqCols.push_back(Column(L"المعدة", 200, AL_RIGHT));
        eqCols.push_back(Column(L"الحالة", 90, AL_CENTER));
        vector<Column> exCols;
        exCols.push_back(Column(L"الاسم", 200, AL_RIGHT));
        vector<Column> shCols;
        shCols.push_back(Column(L"الوردية", 200, AL_RIGHT));

        // the three lists are App state, so the selected row survives every repaint
        a.setEqTable.Set(g_setEquipTable, eqCols, S(34), S(32));
        a.setEqTable.rowCount = (int)a.equipment.size();
        a.setEqTable.Clamp();
        a.setExecTable.Set(g_setExecTable, exCols, S(34), S(32));
        a.setExecTable.rowCount = (int)a.executors.size();
        a.setExecTable.Clamp();
        a.setShiftTable.Set(g_setShiftTable, shCols, S(34), S(32));
        a.setShiftTable.rowCount = (int)a.shifts.size();
        a.setShiftTable.Clamp();

        int bw = S(92), bgap = S(8);
        int bY = 0;
        bY = eqRect.bottom() - S(46);
        AddButton(ID_SET_EQ_ADD, Rect(eqRect.right() - bw, bY, bw, S(34)), L"إضافة", 0);
        AddButton(ID_SET_EQ_EDIT, Rect(eqRect.right() - bw * 2 - bgap, bY, bw, S(34)), L"تعديل", 1);
        AddButton(ID_SET_EQ_DEL, Rect(eqRect.right() - bw * 3 - bgap * 2, bY, bw, S(34)), L"حذف", 2);
        bY = exRect.bottom() - S(46);
        AddButton(ID_SET_EXEC_ADD, Rect(exRect.right() - bw, bY, bw, S(34)), L"إضافة", 0);
        AddButton(ID_SET_EXEC_EDIT, Rect(exRect.right() - bw * 2 - bgap, bY, bw, S(34)), L"تعديل", 1);
        AddButton(ID_SET_EXEC_DEL, Rect(exRect.right() - bw * 3 - bgap * 2, bY, bw, S(34)), L"حذف", 2);
        bY = shRect.bottom() - S(46);
        AddButton(ID_SET_SHIFT_ADD, Rect(shRect.right() - bw, bY, bw, S(34)), L"إضافة", 0);
        AddButton(ID_SET_SHIFT_EDIT, Rect(shRect.right() - bw * 2 - bgap, bY, bw, S(34)), L"تعديل", 1);
        AddButton(ID_SET_SHIFT_DEL, Rect(shRect.right() - bw * 3 - bgap * 2, bY, bw, S(34)), L"حذف", 2);

        AddButton(ID_SET_BACKUP, Rect(c.x, c.bottom() - S(44), S(160), S(34)), L"نسخة احتياطية", 0);
        AddButton(ID_SET_RESTORE, Rect(c.x + S(168), c.bottom() - S(44), S(140), S(34)), L"استعادة", 1);
        break;
    }
    case SC_REPORTS: {
        int y = c.y;
        AddButton(ID_REP_PREV, Rect(c.right() - S(34), y, S(34), bh), L"›", 1);
        AddButton(ID_REP_DATE, Rect(c.right() - S(34) - gap - S(240), y, S(240), bh),
                  ArabicLongDate(a.repDate), 5);
        AddButton(ID_REP_NEXT, Rect(c.right() - S(34) - gap - S(240) - gap - S(34), y, S(34), bh), L"‹", 1);
        int x = c.right() - S(34) - gap - S(240) - gap - S(34);
        AddButton(ID_REP_TODAY, Rect(x - gap - S(80), y, S(80), bh), L"اليوم", 3);
        AddButton(ID_REP_PRINT, Rect(c.x, y, S(90), bh), L"طباعة", 3);
        AddButton(ID_REP_CSV, Rect(c.x + S(90) + gap, y, S(110), bh), L"تصدير Excel", 3);
        AddButton(ID_REP_PDF, Rect(c.x + S(90) + gap * 2 + S(110), y, S(110), bh), L"حفظ PDF", 0);
        g_repTable = Rect(c.x, y + bh + gap, c.w, c.bottom() - y - bh - gap);
        vector<Column> cols;
        cols.push_back(Column(L"رقم العمل", 100, AL_CENTER));
        cols.push_back(Column(L"المعدة", 230, AL_RIGHT));
        cols.push_back(Column(L"نوع العمل", 110, AL_CENTER));
        cols.push_back(Column(L"الحالة", 110, AL_CENTER));
        cols.push_back(Column(L"الوردية", 100, AL_CENTER));
        cols.push_back(Column(L"المنفذين", 190, AL_RIGHT));
        cols.push_back(Column(L"المدة", 80, AL_CENTER));
        cols.push_back(Column(L"الوصف / سبب التوقف", 340, AL_RIGHT));
        a.table.Set(g_repTable, cols, S(38), S(34));
        a.table.rowCount = (int)a.report.rows.size();
        break;
    }
    default: break;
    }
}

// ---------------- screens ----------------
void DrawHome(Graphics& g) {
    App& a = A();

    DrawStatCard(g, g_homeCards[0], L"أعمال اليوم", FormatInt(a.homeStats.total), kPrimary);
    DrawStatCard(g, g_homeCards[1], L"مكتملة", FormatInt(a.homeStats.done), kGreen);
    DrawStatCard(g, g_homeCards[2], L"جارٍ", FormatInt(a.homeStats.running), C(0x25, 0x63, 0xEB));
    DrawStatCard(g, g_homeCards[3], L"متوقفة / متأخرة", FormatInt(a.homeStats.stopped), C(0xB4, 0x53, 0x09));

    a.table.rowCount = (int)a.homeOrders.size();
    a.table.Clamp();
    DrawTableCard(g, a.table);
    if (a.homeOrders.empty()) {
        wstring text = a.homeNote.exists
            ? (L"اليوم متسجل كـ«" + a.homeNote.kind + L"» — لا يوجد أعمال")
            : L"لا يوجد أعمال مسجلة في هذا اليوم — استخدم «تسجيل عمل» أو «لا يوجد أعمال»";
        DrawEmptyRow(g, a.table, text);
    } else {
        int vis = a.table.RowsVisible();
        for (int i = a.table.scroll; i < (int)a.homeOrders.size() && i < a.table.scroll + vis; i++) {
            WorkOrder& o = a.homeOrders[i];
            RowBg(g, a.table, i, i == a.homeSel, i == a.table.hover);
            Rect c0 = a.table.CellRect(i, 0), c1 = a.table.CellRect(i, 1), c2 = a.table.CellRect(i, 2);
            Rect c3 = a.table.CellRect(i, 3), c4 = a.table.CellRect(i, 4), c5 = a.table.CellRect(i, 5);
            Rect c6 = a.table.CellRect(i, 6), c7 = a.table.CellRect(i, 7);
            DrawStr(g, o.number, Rect(c0.x, c0.y, c0.w, c0.h), a.fBody, kText, AL_CENTER);
            DrawStr(g, o.equipmentName, Rect(c1.x + S(10), c1.y, c1.w - S(20), c1.h), a.fBody, kText, AL_RIGHT);
            DrawTypePill(g, c2, o.workType);
            DrawStatusPill(g, c3, o.status);
            DrawStr(g, o.shift, Rect(c4.x, c4.y, c4.w, c4.h), a.fSmall, kMuted, AL_CENTER);
            DrawStr(g, ExecutorsText(a.db, o.id), Rect(c5.x + S(10), c5.y, c5.w - S(20), c5.h),
                    a.fSmall, kMuted, AL_RIGHT);
            DrawStr(g, FormatNum(o.hours, 2), Rect(c6.x, c6.y, c6.w, c6.h), a.fBody, kText, AL_CENTER);
            wstring text = o.description;
            if (o.status == kStatusStopped && !o.stopReason.empty()) text = L"سبب التوقف: " + o.stopReason;
            DrawStr(g, text, Rect(c7.x + S(10), c7.y, c7.w - S(20), c7.h), a.fSmall, kMuted, AL_RIGHT);
        }
    }
}

void DrawNewOrder(Graphics& g) {
    App& a = A();
    DrawCardFrame(g, g_newCard);
    wstring head = a.formId.empty() ? L"تسجيل عمل جديد" : (L"تعديل العمل " + a.formNumber);
    DrawStr(g, head, Rect(g_newCard.x + S(20), g_newCard.y + S(10), g_newCard.w - S(40), S(24)),
            a.fTitle, kText, AL_RIGHT);
    DrawStr(g, a.formId.empty() ? L"رقم العمل بيتولد تلقائيًا عند الحفظ" : L"الرقم محفوظ ومش بيتغير",
            Rect(g_newCard.x + S(20), g_newCard.y + S(34), g_newCard.w - S(40), S(20)),
            a.fSmall, kMuted, AL_RIGHT);

    const wchar_t* labels[6] = { L"التاريخ", L"الوردية", L"الحالة", L"المدة بالساعات",
                                 L"المعدة", L"نوع العمل" };
    for (int i = 0; i < 6; i++) {
        DrawLabel(g, labels[i], Rect(g_newRows[i].x, g_newRows[i].y, g_newRows[i].w, S(18)));
    }
    DrawLabel(g, L"وصف العمل", Rect(g_newDesc.x, g_newDesc.y, g_newDesc.w, S(18)));
    DrawLabel(g, a.formStatus == kStatusStopped ? L"سبب التوقف (مطلوب مع حالة «متوقف»)" : L"سبب التوقف (بيتطلب بس مع «متوقف»)",
              Rect(g_newStop.x, g_newStop.y, g_newStop.w, S(18)));
    if (a.formStatus != kStatusStopped) {
        FillRect(g, Rect(g_newStop.x, g_newStop.y + S(18), g_newStop.w, S(46)), C(0xF1, 0xF4, 0xF8));
    }
    // every label on this screen is built in LayoutScreen from the state; nothing
    // is patched here any more, so a choice shows up as soon as it is made
}

void DrawLog(Graphics& g) {
    App& a = A();
    DrawLabel(g, L"من تاريخ", Rect(g_logFromRect.x, g_logFromRect.y - S(20), g_logFromRect.w, S(18)));
    DrawLabel(g, L"إلى تاريخ", Rect(g_logToRect.x, g_logToRect.y - S(20), g_logToRect.w, S(18)));

    a.table.rowCount = (int)a.logRows.size();
    a.table.Clamp();
    DrawTableCard(g, a.table);
    if (a.logRows.empty()) {
        DrawEmptyRow(g, a.table, a.logTrash ? L"لا يوجد أعمال في المحذوفات" : L"لا يوجد أعمال مطابقة للفلاتر");
    } else {
        int vis = a.table.RowsVisible();
        for (int i = a.table.scroll; i < (int)a.logRows.size() && i < a.table.scroll + vis; i++) {
            WorkOrder& o = a.logRows[i];
            RowBg(g, a.table, i, i == a.logSel, i == a.table.hover);
            Rect c0 = a.table.CellRect(i, 0), c1 = a.table.CellRect(i, 1), c2 = a.table.CellRect(i, 2);
            Rect c3 = a.table.CellRect(i, 3), c4 = a.table.CellRect(i, 4), c5 = a.table.CellRect(i, 5);
            Rect c6 = a.table.CellRect(i, 6), c7 = a.table.CellRect(i, 7);
            DrawStr(g, o.number, Rect(c0.x, c0.y, c0.w, c0.h), a.fBody, kText, AL_CENTER);
            DrawStr(g, DateWithDay(o.date), Rect(c1.x, c1.y, c1.w, c1.h), a.fSmall, kMuted, AL_CENTER);
            DrawStr(g, o.equipmentName, Rect(c2.x + S(10), c2.y, c2.w - S(20), c2.h), a.fBody, kText, AL_RIGHT);
            DrawTypePill(g, c3, o.workType);
            DrawStatusPill(g, c4, o.status);
            DrawStr(g, o.shift, Rect(c5.x, c5.y, c5.w, c5.h), a.fSmall, kMuted, AL_CENTER);
            DrawStr(g, ExecutorsText(a.db, o.id), Rect(c6.x + S(10), c6.y, c6.w - S(20), c6.h),
                    a.fSmall, kMuted, AL_RIGHT);
            DrawStr(g, FormatNum(o.hours, 2), Rect(c7.x, c7.y, c7.w, c7.h), a.fBody, kText, AL_CENTER);
        }
    }
    int pages = (int)((a.logRows.size() + a.logPageSize - 1) / a.logPageSize);
    if (pages < 1) pages = 1;
    wstring pager = Fmt(L"صفحة %d من %d — %d عمل", a.logPage + 1, pages, (int)a.logRows.size());
    DrawStr(g, pager, Rect(g_content.x + S(120), g_content.bottom() - S(36), S(400), S(28)),
            a.fSmall, kMuted, AL_RIGHT);
}

void DrawEquipment(Graphics& g) {
    App& a = A();
    DrawCardFrame(g, g_eqCard);
    DrawStr(g, L"كارت المعدة", Rect(g_eqCard.x + S(20), g_eqCard.y + S(10), g_eqCard.w - S(40), S(24)),
            a.fTitle, kText, AL_RIGHT);
    struct Row { const wchar_t* label; wstring value; };
    vector<Row> rows;
    if (a.eqId.empty()) {
        DrawStr(g, L"اختر معدة من القائمة لعرض كارت المعدة وسجل أعمالها.",
                Rect(g_eqCard.x + S(20), g_eqCard.y + S(60), g_eqCard.w - S(40), S(24)),
                a.fBody, kMuted, AL_RIGHT);
    } else {
        Row r1; r1.label = L"الكود"; r1.value = a.eqCard.code; rows.push_back(r1);
        Row r2; r2.label = L"النوع"; r2.value = a.eqCard.type; rows.push_back(r2);
        Row r3; r3.label = L"القدرة"; r3.value = a.eqCard.power; rows.push_back(r3);
        Row r4; r4.label = L"الجهد"; r4.value = a.eqCard.voltage; rows.push_back(r4);
        Row r5; r5.label = L"موقع التركيب"; r5.value = a.eqCard.location; rows.push_back(r5);
        Row r6; r6.label = L"تاريخ التشغيل"; r6.value = a.eqCard.commissionDate.empty() ? L"—" : DateWithDay(a.eqCard.commissionDate); rows.push_back(r6);
        Row r7; r7.label = L"الحالة"; r7.value = a.eqCard.state; rows.push_back(r7);
        Row r8; r8.label = L"آخر اختبار دوري"; r8.value = a.eqCard.lastTestDate.empty() ? L"—" : DateWithDay(a.eqCard.lastTestDate); rows.push_back(r8);
        int colW = (g_eqCard.w - S(40)) / 4;
        for (size_t i = 0; i < rows.size(); i++) {
            int col = (int)(i % 4);
            int line = (int)(i / 4);
            Rect cell(g_eqCard.x + g_eqCard.w - S(20) - colW * (col + 1), g_eqCard.y + S(46) + S(46) * line,
                      colW, S(42));
            DrawStr(g, rows[i].label, Rect(cell.x + S(10), cell.y, cell.w - S(20), S(16)), a.fSmall, kMuted, AL_RIGHT);
            DrawStr(g, rows[i].value.empty() ? wstring(L"—") : rows[i].value,
                    Rect(cell.x + S(10), cell.y + S(16), cell.w - S(20), S(22)), a.fBold, kText, AL_RIGHT);
        }
    }

    DrawStatCard(g, g_eqStats[0], L"إجمالي الأعمال", FormatInt(a.eqHistoryCount), kPrimary);
    DrawStatCard(g, g_eqStats[1], L"آخر عمل", a.eqLastWork.empty() ? L"—" : DateWithDay(a.eqLastWork),
                 C(0x0E, 0x60, 0x8A));
    DrawStatCard(g, g_eqStats[2], L"آخر اختبار دوري", a.eqLastTest.empty() ? L"—" : DateWithDay(a.eqLastTest),
                 C(0x5B, 0x21, 0xB6));

    a.table.rowCount = (int)a.eqHistory.size();
    a.table.Clamp();
    DrawTableCard(g, a.table);
    if (a.eqHistory.empty()) {
        DrawEmptyRow(g, a.table, a.eqId.empty() ? L"اختر معدة" : L"لا يوجد أعمال مسجلة على هذه المعدة");
    } else {
        int vis = a.table.RowsVisible();
        for (int i = a.table.scroll; i < (int)a.eqHistory.size() && i < a.table.scroll + vis; i++) {
            WorkOrder& o = a.eqHistory[i];
            RowBg(g, a.table, i, false, i == a.table.hover);
            Rect c0 = a.table.CellRect(i, 0), c1 = a.table.CellRect(i, 1), c2 = a.table.CellRect(i, 2);
            Rect c3 = a.table.CellRect(i, 3), c4 = a.table.CellRect(i, 4), c5 = a.table.CellRect(i, 5);
            Rect c6 = a.table.CellRect(i, 6);
            DrawStr(g, DateWithDay(o.date), Rect(c0.x, c0.y, c0.w, c0.h), a.fSmall, kMuted, AL_CENTER);
            DrawStr(g, o.number, Rect(c1.x, c1.y, c1.w, c1.h), a.fBody, kText, AL_CENTER);
            DrawTypePill(g, c2, o.workType);
            DrawStatusPill(g, c3, o.status);
            DrawStr(g, ExecutorsText(a.db, o.id), Rect(c4.x + S(10), c4.y, c4.w - S(20), c4.h),
                    a.fSmall, kMuted, AL_RIGHT);
            DrawStr(g, FormatNum(o.hours, 2), Rect(c5.x, c5.y, c5.w, c5.h), a.fBody, kText, AL_CENTER);
            DrawStr(g, o.description, Rect(c6.x + S(10), c6.y, c6.w - S(20), c6.h), a.fSmall, kMuted, AL_RIGHT);
        }
    }
}

void DrawSettings(Graphics& g) {
    App& a = A();
    int gap = S(10);
    int thirdW = (g_content.w - gap * 2) / 3;
    Rect eqRect(g_content.x + g_content.w - thirdW, g_content.y, thirdW,
                g_content.bottom() - g_content.y - S(96));
    Rect exRect(g_content.x + g_content.w - thirdW * 2 - gap, g_content.y, thirdW,
                g_content.bottom() - g_content.y - S(96));
    Rect shRect(g_content.x, g_content.y, thirdW, g_content.bottom() - g_content.y - S(96));
    DrawCardFrame(g, eqRect);
    DrawCardFrame(g, exRect);
    DrawCardFrame(g, shRect);
    DrawStr(g, L"قائمة المعدات", Rect(eqRect.x + S(16), eqRect.y + S(10), eqRect.w - S(32), S(24)),
            a.fBold, kText, AL_RIGHT);
    DrawStr(g, L"أسماء المنفذين", Rect(exRect.x + S(16), exRect.y + S(10), exRect.w - S(32), S(24)),
            a.fBold, kText, AL_RIGHT);
    DrawStr(g, L"الورديات", Rect(shRect.x + S(16), shRect.y + S(10), shRect.w - S(32), S(24)),
            a.fBold, kText, AL_RIGHT);

    // equipment
    DrawTableCard(g, a.setEqTable);
    int vis = a.setEqTable.RowsVisible();
    for (int i = a.setEqTable.scroll; i < (int)a.equipment.size() && i < a.setEqTable.scroll + vis; i++) {
        Equipment& e = a.equipment[i];
        RowBg(g, a.setEqTable, i, i == a.setEqTable.sel, i == a.setEqTable.hover);
        Rect c0 = a.setEqTable.CellRect(i, 0), c1 = a.setEqTable.CellRect(i, 1);
        Rect c2 = a.setEqTable.CellRect(i, 2);
        DrawStr(g, e.code, Rect(c0.x, c0.y, c0.w, c0.h), a.fSmall, kMuted, AL_CENTER);
        DrawStr(g, e.name, Rect(c1.x + S(8), c1.y, c1.w - S(16), c1.h), a.fBody, kText, AL_RIGHT);
        DrawStr(g, e.state, Rect(c2.x, c2.y, c2.w, c2.h), a.fSmall, kMuted, AL_CENTER);
    }
    if (a.equipment.empty()) DrawEmptyRow(g, a.setEqTable, L"أضف معدات من زر إضافة");

    // executors
    DrawTableCard(g, a.setExecTable);
    vis = a.setExecTable.RowsVisible();
    for (int i = a.setExecTable.scroll; i < (int)a.executors.size() && i < a.setExecTable.scroll + vis; i++) {
        RowBg(g, a.setExecTable, i, i == a.setExecTable.sel, i == a.setExecTable.hover);
        Rect c0 = a.setExecTable.CellRect(i, 0);
        DrawStr(g, a.executors[i].name, Rect(c0.x + S(10), c0.y, c0.w - S(20), c0.h), a.fBody, kText,
                AL_RIGHT);
    }
    if (a.executors.empty()) DrawEmptyRow(g, a.setExecTable, L"أضف أسماء المنفذين");

    // shifts
    DrawTableCard(g, a.setShiftTable);
    vis = a.setShiftTable.RowsVisible();
    for (int i = a.setShiftTable.scroll; i < (int)a.shifts.size() && i < a.setShiftTable.scroll + vis; i++) {
        RowBg(g, a.setShiftTable, i, i == a.setShiftTable.sel, i == a.setShiftTable.hover);
        Rect c0 = a.setShiftTable.CellRect(i, 0);
        DrawStr(g, a.shifts[i], Rect(c0.x + S(10), c0.y, c0.w - S(20), c0.h), a.fBody, kText, AL_RIGHT);
    }
    if (a.shifts.empty()) DrawEmptyRow(g, a.setShiftTable, L"أضف الورديات");
}

void DrawReports(Graphics& g) {
    App& a = A();
    // Title/subtitle are carried by the printed report; on screen the toolbar row
    // already holds the date field, so drawing them here overlaps it.
    a.table.rowCount = (int)a.report.rows.size();
    a.table.Clamp();
    DrawTableCard(g, a.table);
    if (a.report.rows.empty()) {
        DrawEmptyRow(g, a.table, L"لا يوجد أعمال في هذا اليوم");
    } else {
        int vis = a.table.RowsVisible();
        for (int i = a.table.scroll; i < (int)a.report.rows.size() && i < a.table.scroll + vis; i++) {
            ReportRow& r = a.report.rows[i];
            RowBg(g, a.table, i, false, i == a.table.hover);
            for (size_t k = 0; k < a.table.cols.size() && k < r.cells.size(); k++) {
                Rect cell = a.table.CellRect(i, (int)k);
                if (k == 2) { DrawTypePill(g, cell, r.cells[k]); continue; }
                if (k == 3) { DrawStatusPill(g, cell, r.cells[k]); continue; }
                int align = a.table.cols[k].align;
                Rect inner = (align == AL_RIGHT) ? Rect(cell.x + S(10), cell.y, cell.w - S(20), cell.h) : cell;
                DrawStr(g, r.cells[k], inner, k == 7 ? a.fSmall : a.fBody, kText, align);
            }
        }
    }
    DrawStr(g, a.report.footer, Rect(g_content.x, g_content.bottom() - S(28), g_content.w, S(22)),
            a.fSmall, kMuted, AL_RIGHT);
}

}  // namespace ui
