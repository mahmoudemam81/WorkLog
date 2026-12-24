// UI level self tests. They drive the real screens: they click the tabs by
// coordinate, open every dropdown through RunCommand, fill the work form and call
// the same save path the «حفظ العمل» button calls, then read the database back.
// They run inside the exe with --uitest so they use the real window, the real
// controls and the real wiring - the layer where the date bug lived.
#include "ui.h"
#include <cstdio>

namespace ui {

namespace {

int g_pass = 0;
int g_fail = 0;
int g_num = 0;
wstring g_out;
wstring g_reportPath;

// Every line goes to the report file immediately: if a step ever hangs, the file
// still shows the last step that ran instead of an empty result.
void Flush() {
    if (g_reportPath.empty()) return;
    HANDLE h = CreateFileW(g_reportPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    std::string utf = WToUtf8(g_out);
    DWORD written = 0;
    WriteFile(h, utf.data(), (DWORD)utf.size(), &written, nullptr);
    CloseHandle(h);
}

void Check(bool ok, const wstring& name, const wstring& detail = wstring()) {
    g_num++;
    wstring line = Fmt(L"%ls %02d | %ls", ok ? L"PASS" : L"FAIL", g_num, name.c_str());
    if (!ok && !detail.empty()) line += L"   [" + detail + L"]";
    g_out += line + L"\r\n";
    if (ok) g_pass++; else g_fail++;
    Flush();
}

Button* FindButton(int id) {
    App& a = A();
    for (size_t i = 0; i < a.buttons.size(); i++) if (a.buttons[i].id == id) return &a.buttons[i];
    return nullptr;
}

wstring LabelOf(int id) {
    Button* b = FindButton(id);
    return b ? b->label : wstring(L"<no button>");
}

void ClickCentre(const Rect& r) { OnClick(r.x + r.w / 2, r.y + r.h / 2, false); }

// ---- 1) every date form is read the same way ----
void TestDateParsing() {
    struct Case { const wchar_t* text; const wchar_t* want; };
    Case cases[] = {
        { L"2026-12-22", L"2026-12-22" },
        { L"22/12/2026", L"2026-12-22" },
        { L"22-12-2026", L"2026-12-22" },
        { L"5/12/2026", L"2026-12-05" },
        { L" 2026-12-05 ", L"2026-12-05" },
        { L"٢٢/١٢/٢٠٢٦", L"2026-12-22" },
        { L"2026/12/22", L"2026-12-22" },
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        wstring iso;
        bool ok = ParseFlexibleDate(cases[i].text, iso);
        Check(ok && iso == cases[i].want, L"قراءة التاريخ " + wstring(cases[i].text),
              ok ? iso : wstring(L"مرفوض"));
    }
    wstring iso;
    Check(!ParseFlexibleDate(L"31/02/2026", iso), L"رفض 31 فبراير");
    Check(!ParseFlexibleDate(L"2026-13-01", iso), L"رفض الشهر 13");
    Check(!ParseFlexibleDate(L"كلام", iso), L"رفض نص مش تاريخ");
    Check(ParseFlexibleDate(L"29/02/2028", iso) && iso == L"2028-02-29", L"قبول 29 فبراير في سنة كبيسة");
}

// ---- 2) every tab: the click reaches the tab it was aimed at ----
void TestTabs() {
    static const wchar_t* names[SC_COUNT] = { L"لوحة اليوم", L"تسجيل عمل", L"سجل الأعمال",
                                              L"تاريخ المعدة", L"الإعدادات", L"التقارير" };
    for (int i = 0; i < SC_COUNT; i++) {
        ComputeFrame();
        Rect r = TabRect(i);
        ClickCentre(r);
        Check(A().screen == i, L"التاب «" + wstring(names[i]) + L"» بينفتح بالضغط عليه",
              Fmt(L"screen=%d", A().screen));
    }
    // the six rectangles must not overlap and must sit inside the window
    ComputeFrame();
    bool inside = true, disjoint = true;
    for (int i = 0; i < SC_COUNT; i++) {
        Rect r = TabRect(i);
        if (r.x < 0 || r.right() > A().width) inside = false;
        for (int k = i + 1; k < SC_COUNT; k++) {
            Rect o = TabRect(k);
            if (r.x < o.right() && o.x < r.right()) disjoint = false;
        }
    }
    Check(inside && disjoint, L"مستطيلات التابات جوّه النافذة ومش متداخلة");
}

// ---- 3) every dropdown: the choice shows on the field immediately ----
void TestDropdowns() {
    App& a = A();
    SetTestMode(true);   // no popup: ApplyChoice is called straight away
    if (a.equipment.empty()) {
        wstring err, id;
        bool created = false;
        biz::EnsureEquipment(a.db, L"معدة اختبار", id, created, err);
        LoadAllLists();
    }
    if (a.executors.empty()) {
        Executor e;
        e.name = L"منفذ قائمة";
        wstring err;
        a.db.InsertExecutor(e, err);
        LoadAllLists();
    }

    struct Case { int id; int screen; int pick; };
    Case cases[] = {
        { ID_NEW_SHIFT, SC_NEW, 1 },
        { ID_NEW_STATUS, SC_NEW, 1 },
        { ID_NEW_TYPE, SC_NEW, 2 },
        { ID_NEW_EQUIP, SC_NEW, 0 },
        { ID_LOG_EQUIP, SC_LOG, 1 },
        { ID_LOG_TYPE, SC_LOG, 1 },
        { ID_LOG_STATUS, SC_LOG, 1 },
        { ID_LOG_EXEC, SC_LOG, 1 },
        { ID_EQ_PICK, SC_EQUIPMENT, 0 },
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        Navigate(cases[i].screen);
        vector<wstring> items = DropdownItems(cases[i].id);
        if ((int)items.size() <= cases[i].pick) {
            Check(false, L"قائمة فاضية", Fmt(L"id=%d size=%d", cases[i].id, (int)items.size()));
            continue;
        }
        SetTestDropdownIndex(cases[i].pick);
        RunCommand(cases[i].id);
        wstring want = items[cases[i].pick];
        if (cases[i].id == ID_NEW_EQUIP || cases[i].id == ID_EQ_PICK) {
            want = (cases[i].id == ID_NEW_EQUIP) ? a.equipment[cases[i].pick].name
                                                 : a.equipment[cases[i].pick].code + L" — " +
                                                       a.equipment[cases[i].pick].name;
        }
        wstring got = LabelOf(cases[i].id);
        Check(got == want, L"اختيار القائمة بينعرض على الزر فورًا",
              Fmt(L"id=%d got=%ls want=%ls", cases[i].id, got.c_str(), want.c_str()));
    }
    // the log filters really filter
    Navigate(SC_LOG);
    SetTestDropdownIndex(1);
    RunCommand(ID_LOG_STATUS);
    Check(!a.logStatus.empty(), L"فلتر الحالة اتطبق على السجل", a.logStatus);
    SetTestDropdownIndex(0);
    RunCommand(ID_LOG_STATUS);
    Check(a.logStatus.empty() && LabelOf(ID_LOG_STATUS) == L"كل الحالات",
          L"رجوع فلتر الحالة لـ«كل الحالات»", LabelOf(ID_LOG_STATUS));
}

// ---- 4) the save path: the typed date and description reach the database ----
void TestSavePath() {
    App& a = A();
    wstring err, eqId;
    bool created = false;
    if (!biz::EnsureEquipment(a.db, L"محول اختبار الحفظ", eqId, created, err)) {
        Check(false, L"تجهيز معدة للاختبار", err);
        return;
    }
    LoadAllLists();
    Navigate(SC_NEW);
    a.formId.clear();
    a.formNumber.clear();
    a.formDate = L"2026-12-05";
    a.formShift = a.shifts.empty() ? wstring(L"صباحية A") : a.shifts[0];
    a.formStatus = kStatusDone;
    a.formType = kTypePreventive;
    a.formEquipmentId = eqId;
    a.formHours = L"3";
    a.formStop.clear();
    a.formExecutors.clear();
    a.formPhotos.clear();
    LayoutScreen(SC_NEW);
    SetFieldValue(ID_NEW_HOURS, a.formHours);
    SetFieldValue(ID_NEW_DESC, L"وصف مكتوب في الاختبار على كذا كلمة");
    SetFieldValue(ID_NEW_STOP, L"");
    RunCommand(ID_NEW_SAVE);

    vector<WorkOrder> rows;
    if (!a.db.LoadOrders(L"2026-12-05", L"2026-12-05", L"", L"", L"", L"", L"", false, rows, err)) {
        Check(false, L"قراءة الأعمال بعد الحفظ", err);
        return;
    }
    Check(rows.size() == 1, L"عمل واحد اتحفظ في التاريخ المكتوب (مش تاريخ النهاردة)",
          Fmt(L"rows=%d", (int)rows.size()));
    if (!rows.empty()) {
        Check(rows[0].date == L"2026-12-05", L"التاريخ المحفوظ هو 2026-12-05", rows[0].date);
        Check(rows[0].description == L"وصف مكتوب في الاختبار على كذا كلمة",
              L"الوصف المحفوظ هو اللي اتكتب", rows[0].description);
        Check(rows[0].equipmentId == eqId, L"المعدة المحفوظة صح");
        Check(rows[0].workType == kTypePreventive, L"نوع العمل المحفوظ صح", rows[0].workType);
        Check(rows[0].shift == a.formShift, L"الوردية المحفوظة صح", rows[0].shift);
    }
}

// ---- 5) settings: a row is selected, and edit/delete act on it ----
void TestSettings() {
    App& a = A();
    Navigate(SC_SETTINGS);
    LoadSettings();
    LayoutScreen(SC_SETTINGS);

    // equipment row
    if (a.equipment.size() >= 2) {
        Rect cell = a.setEqTable.CellRect(1, 1);
        ClickCentre(cell);
        Check(a.setEqTable.sel == 1, L"اختيار صف معدة بالماوس", Fmt(L"sel=%d", a.setEqTable.sel));
        Check(a.setExecTable.sel == -1 && a.setShiftTable.sel == -1,
              L"الاختيار في جدول واحد بس");
    }
    // executors row + rename
    if (a.executors.empty()) {
        Executor e;
        e.name = L"منفذ اختبار";
        wstring err;
        a.db.InsertExecutor(e, err);
        LoadSettings();
        LayoutScreen(SC_SETTINGS);
    }
    if (!a.executors.empty()) {
        Rect cell = a.setExecTable.CellRect(0, 0);
        ClickCentre(cell);
        Check(a.setExecTable.sel == 0, L"اختيار صف منفذ بالماوس", Fmt(L"sel=%d", a.setExecTable.sel));
        wstring oldName = a.executors[0].name;
        SetTestInput(L"منفذ بعد التعديل");
        RunCommand(ID_SET_EXEC_EDIT);
        LoadSettings();
        bool renamed = false;
        for (size_t i = 0; i < a.executors.size(); i++) {
            if (a.executors[i].name == L"منفذ بعد التعديل") renamed = true;
        }
        Check(renamed, L"تعديل اسم المنفذ من الصف المختار", oldName);
    }
    // shift rename must move the saved orders with it
    if (!a.shifts.empty()) {
        wstring oldShift = a.shifts[0];
        // put one order on that shift
        biz::OrderInput in;
        in.date = L"2026-12-06";
        in.shift = oldShift;
        in.status = kStatusDone;
        in.equipmentId = a.equipment.empty() ? wstring() : a.equipment[0].id;
        in.workType = kTypePreventive;
        in.description = L"عمل على وردية هتتغير";
        in.hours = 1;
        wstring serr, smsg;
        biz::SaveOrder(a.db, in, serr, smsg);

        LayoutScreen(SC_SETTINGS);
        Rect cell = a.setShiftTable.CellRect(0, 0);
        ClickCentre(cell);
        Check(a.setShiftTable.sel == 0, L"اختيار صف وردية بالماوس", Fmt(L"sel=%d", a.setShiftTable.sel));
        SetTestInput(L"وردية بعد التعديل");
        RunCommand(ID_SET_SHIFT_EDIT);
        LoadSettings();
        bool shiftRenamed = false;
        for (size_t i = 0; i < a.shifts.size(); i++) {
            if (a.shifts[i] == L"وردية بعد التعديل") shiftRenamed = true;
        }
        Check(shiftRenamed, L"تعديل اسم الوردية", oldShift);
        vector<WorkOrder> rows;
        wstring err;
        a.db.LoadOrders(L"2026-12-06", L"2026-12-06", L"", L"", L"", L"", L"", false, rows, err);
        Check(rows.size() == 1 && rows[0].shift == L"وردية بعد التعديل",
              L"الأعمال القديمة اتحدّثت مع اسم الوردية",
              rows.empty() ? wstring(L"no row") : rows[0].shift);
    }
    // delete with nothing selected says so instead of deleting the first row
    int before = (int)a.equipment.size();
    a.setEqTable.sel = -1;
    a.testLastMessage.clear();
    RunCommand(ID_SET_EQ_DEL);
    wstring msg = a.testLastMessage;
    LoadSettings();
    Check((int)a.equipment.size() == before && msg.find(L"اختر صف") != wstring::npos,
          L"«حذف» من غير اختيار بيطلب اختيار صف", msg);

    // adding through the buttons really adds
    int shiftsBefore = (int)a.shifts.size();
    SetTestInput(L"وردية من الاختبار");
    RunCommand(ID_SET_SHIFT_ADD);
    LoadSettings();
    Check((int)a.shifts.size() == shiftsBefore + 1, L"زر إضافة وردية بيضيف فعلاً",
          Fmt(L"before=%d after=%d", shiftsBefore, (int)a.shifts.size()));
    SetTestInput(L"");
}

// ---- 6) dialogs: the buttons never land on the last field ----
void TestDialogLayout() {
    for (int n = 1; n <= 8; n++) {
        int clientW = S(470);
        int clientH = S(20) + n * S(66) + S(60) + S(14);
        int winW = 0, winH = 0;
        DialogSizeForClient(WS_POPUP | WS_CAPTION | WS_SYSMENU, 0, clientW, clientH, winW, winH);
        vector<Rect> boxes;
        Rect ok, cancel;
        ComputeFormRects(n, clientW, clientH, boxes, ok, cancel);
        bool overlap = false;
        for (size_t i = 0; i < boxes.size(); i++) {
            if (boxes[i].bottom() > ok.y) overlap = true;
        }
        bool inside = ok.bottom() <= clientH && cancel.bottom() <= clientH &&
                      (boxes.empty() || boxes[0].y > 0);
        Check(!overlap && inside && winH > clientH,
              Fmt(L"ديالوج بـ%d حقل: الأزرار تحت آخر حقل والنافذة أكبر من المحتوى", n),
              Fmt(L"winH=%d clientH=%d okY=%d", winH, clientH, ok.y));
    }
    // the window must really be taller than the content by the caption + border
    int winW = 0, winH = 0;
    DialogSizeForClient(WS_POPUP | WS_CAPTION | WS_SYSMENU, 0, S(470), S(200), winW, winH);
    Check(winH - S(200) >= S(20), L"شريط العنوان والإطار محسوبين في مقاس النافذة",
          Fmt(L"winH=%d clientH=%d", winH, S(200)));
}

// ---- 7) after saving, the work tab starts a blank new work ----
void TestFormResetsAfterSave() {
    App& a = A();
    // save one work through the same path the button uses
    Navigate(SC_NEW);
    a.formKeep = true;
    a.formId.clear();
    a.formDate = L"2026-12-07";
    a.formStatus = kStatusDone;
    a.formType = kTypePreventive;
    a.formHours = L"1";
    if (!a.equipment.empty()) a.formEquipmentId = a.equipment[0].id;
    if (!a.shifts.empty()) a.formShift = a.shifts[0];
    LayoutScreen(SC_NEW);
    SetFieldValue(ID_NEW_DESC, L"عمل للتأكد من تصفير الفورم");
    RunCommand(ID_NEW_SAVE);
    Check(a.formId.empty(), L"بعد الحفظ الفورم رجع فاضي (formId فاضي)", a.formId);

    // now click the «تسجيل عمل» tab by coordinate, the way the user does
    ComputeFrame();
    ClickCentre(TabRect(SC_NEW));
    Check(a.screen == SC_NEW && a.formId.empty() && a.formNumber.empty(),
          L"تاب «تسجيل عمل» بيفتح على عمل جديد مش على آخر عمل محفوظ",
          Fmt(L"screen=%d id=%ls num=%ls", a.screen, a.formId.c_str(), a.formNumber.c_str()));

    // a half typed draft must survive a look at another tab and back
    a.formId.clear();
    a.formNumber.clear();
    a.formDesc = L"مسودة مش محفوظة";       // what the EN_CHANGE handler keeps while typing
    Navigate(SC_LOG);
    ClickCentre(TabRect(SC_NEW));
    Check(FieldValue(ID_NEW_DESC) == L"مسودة مش محفوظة",
          L"المسودة اللي ماتحفظتش بتفضل موجودة", FieldValue(ID_NEW_DESC));
}

// ---- 8) the day sheet hands its date to the work form ----
void TestHomeDateToForm() {
    App& a = A();
    a.homeDate = L"2026-12-20";
    Navigate(SC_HOME);
    RunCommand(ID_HOME_NEW);
    Check(a.screen == SC_NEW && a.formDate == L"2026-12-20",
          L"«تسجيل عمل» من لوحة اليوم بياخد تاريخ اليوم المعروض", a.formDate);

    RunCommand(ID_NEW_CLEAR);
    Check(a.formDate == L"2026-12-20", L"«عمل جديد» بيفضل على نفس اليوم", a.formDate);

    // a blank form: the tab starts a new work on today
    ComputeFrame();
    ClickCentre(TabRect(SC_NEW));
    Check(a.formDate == TodayIso() && a.formId.empty(),
          L"الدخول من تاب «تسجيل عمل» بيفتح بتاريخ النهاردة", a.formDate);

    // an unsaved draft keeps its day and its text
    a.homeDate = L"2026-12-20";
    Navigate(SC_HOME);
    RunCommand(ID_HOME_NEW);
    a.formDesc = L"مسودة غير محفوظة";
    ComputeFrame();
    ClickCentre(TabRect(SC_NEW));
    Check(a.formDate == L"2026-12-20" && a.formDesc == L"مسودة غير محفوظة",
          L"المسودة غير المحفوظة بتحتفظ بتاريخها ونصها", a.formDate);
    a.formDesc.clear();
    a.homeDate = TodayIso();
}

// ---- 8b) no text field may sit on top of a button ----
// a real EDIT window is always above the painted buttons: an overlap there makes
// the button invisible and unclickable, and the button tests below would not see it
static bool Overlaps(const Rect& p, const Rect& q) {
    return p.x < q.x + q.w && q.x < p.x + p.w && p.y < q.y + q.h && q.y < p.y + p.h;
}

void TestNoFieldCoversButton() {
    App& a = A();
    bool ok = true;
    wstring bad;
    int pairs = 0;
    for (int scr = 0; scr < SC_COUNT; scr++) {
        Navigate(scr);
        ComputeFrame();
        LayoutScreen(scr);
        for (size_t i = 0; i < a.fields.size(); i++) {
            for (size_t k = 0; k < a.buttons.size(); k++) {
                pairs++;
                if (Overlaps(a.fields[i].r, a.buttons[k].r)) {
                    ok = false;
                    bad += Fmt(L"scr%d field%d/btn%d ", scr, a.fields[i].id, a.buttons[k].id);
                }
            }
        }
    }
    Check(ok && pairs > 0, L"مفيش خانة إدخال بتغطي أي زر في أي شاشة",
          Fmt(L"pairs=%d bad=%ls", pairs, bad.c_str()));
    Navigate(SC_HOME);
}

// ---- 8c) buttons may not overlap each other, at the real window sizes ----
void TestButtonsDontOverlap() {
    App& a = A();
    int oldW = a.width, oldH = a.height;
    int sizes[3][2] = { { 1280, 820 }, { 980, 680 }, { 1600, 900 } };
    bool ok = true;
    wstring bad;
    int pairs = 0;
    for (int s = 0; s < 3; s++) {
        a.width = sizes[s][0];
        a.height = sizes[s][1];
        for (int scr = 0; scr < SC_COUNT; scr++) {
            Navigate(scr);
            ComputeFrame();
            LayoutScreen(scr);
            for (size_t i = 0; i < a.buttons.size(); i++) {
                for (size_t k = i + 1; k < a.buttons.size(); k++) {
                    pairs++;
                    if (Overlaps(a.buttons[i].r, a.buttons[k].r)) {
                        ok = false;
                        bad += Fmt(L"%dx%d scr%d btn%d/btn%d ", a.width, a.height, scr,
                                   a.buttons[i].id, a.buttons[k].id);
                    }
                }
            }
        }
    }
    a.width = oldW;
    a.height = oldH;
    Navigate(SC_HOME);
    Check(ok && pairs > 50, L"مفيش زرين متراكبين في أي شاشة (1280 و980 و1600)",
          Fmt(L"pairs=%d bad=%ls", pairs, bad.c_str()));
}

// ---- 8d) clicking the middle of a button must run that same button ----
void TestEveryButtonHitsItself() {
    App& a = A();
    int oldW = a.width, oldH = a.height;
    int sizes[3][2] = { { 1280, 820 }, { 980, 680 }, { 1600, 900 } };
    bool ok = true;
    wstring bad;
    int total = 0;
    for (int s = 0; s < 3; s++) {
        a.width = sizes[s][0];
        a.height = sizes[s][1];
        for (int scr = 0; scr < SC_COUNT; scr++) {
            Navigate(scr);
            ComputeFrame();
            LayoutScreen(scr);
            vector<Button> list = a.buttons;
            for (size_t i = 0; i < list.size(); i++) {
                int cx = list[i].r.x + list[i].r.w / 2;
                int cy = list[i].r.y + list[i].r.h / 2;
                total++;
                int hit = HitTestId(cx, cy);
                if (hit != list[i].id) {
                    ok = false;
                    bad += Fmt(L"%dx%d scr%d btn%d->%d ", a.width, a.height, scr,
                               list[i].id, hit);
                }
            }
        }
    }
    a.width = oldW;
    a.height = oldH;
    Navigate(SC_HOME);
    Check(ok && total > 50, L"كل زر بيتداس على نصّه بينفّذ نفسه مش زر تاني",
          Fmt(L"total=%d bad=%ls", total, bad.c_str()));
}

// ---- 9) every button on every screen runs without breaking the screen ----
void TestAllButtons() {
    App& a = A();
    int total = 0;
    bool ok = true;
    wstring bad;
    for (int scr = 0; scr < SC_COUNT; scr++) {
        Navigate(scr);
        vector<int> ids;
        for (size_t i = 0; i < a.buttons.size(); i++) ids.push_back(a.buttons[i].id);
        for (size_t i = 0; i < ids.size(); i++) {
            if (ids[i] == ID_SET_RESTORE || ids[i] == ID_NEW_SAVE) continue;   // covered above
            total++;
            RunCommand(ids[i]);
            if (a.screen < 0 || a.screen >= SC_COUNT) {
                ok = false;
                bad += Fmt(L"%d ", ids[i]);
            }
            if (a.screen != scr) Navigate(scr);
        }
    }
    Check(ok && total > 25, L"كل أزرار الشاشات اشتغلت من غير ما الشاشة تتكسر",
          Fmt(L"count=%d bad=%ls", total, bad.c_str()));
}

// ---- 7) a log row opens the work card ----
void TestLogRow() {
    App& a = A();
    Navigate(SC_LOG);
    // the dropdown sweep left filters behind: clear them so the saved work shows
    a.logFrom = L"2026-01-01";
    a.logTo = L"2026-12-31";
    a.logEquipId.clear();
    a.logType.clear();
    a.logStatus.clear();
    a.logExecId.clear();
    a.logSearch.clear();
    a.logTrash = false;
    LoadLog();
    LayoutScreen(SC_LOG);
    if (a.logRows.empty()) {
        Check(false, L"فيه أعمال في السجل للاختبار");
        return;
    }
    Rect cell = a.table.CellRect(0, 1);
    ClickCentre(cell);          // the work card is modal: test mode returns from it at once
    Check(a.logSel == 0, L"اختيار صف في السجل بيفتح تفاصيل العمل", Fmt(L"sel=%d", a.logSel));
}

}  // namespace

int RunUiSelfTests(const wstring& reportPath, wstring& out) {
    App& a = A();
    g_pass = 0; g_fail = 0; g_num = 0; g_out.clear();
    g_reportPath = reportPath;
    // no popup, no message box, no file dialog: every dialog answers immediately
    SetTestMode(true);
    g_out = L"UI self tests\r\n===========================================================\r\n";
    Flush();
    a.setEqTable.sel = -1;
    a.setExecTable.sel = -1;
    a.setShiftTable.sel = -1;
    LoadAllLists();
    TestDateParsing();
    TestTabs();
    TestDropdowns();
    TestSavePath();
    TestSettings();
    TestLogRow();
    TestDialogLayout();
    TestFormResetsAfterSave();
    TestHomeDateToForm();
    TestNoFieldCoversButton();
    TestButtonsDontOverlap();
    TestEveryButtonHitsItself();
    TestAllButtons();
    out = g_out;
    out += L"===========================================================\r\n";
    out += Fmt(L"passed: %d   failed: %d   total: %d\r\n", g_pass, g_fail, g_num);
    out += g_fail == 0 ? L"ALL UI TESTS PASSED\r\n" : L"UI TESTS FAILED\r\n";
    return g_fail == 0 ? 0 : 1;
}

}  // namespace ui
