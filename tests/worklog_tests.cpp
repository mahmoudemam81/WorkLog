// Unit tests for the daily work log rules. They link against the same db.cpp and
// biz_rules.cpp the application uses, and run on a throw-away database.
#include "../src/business.h"
#include "sqlite3.h"
#include <cstdio>

static int g_pass = 0;
static int g_fail = 0;
static int g_num = 0;

static void Check(bool ok, const wstring& name, const wstring& detail = wstring()) {
    g_num++;
    wstring line = Fmt(L"%ls %02d | %ls", ok ? L"PASS" : L"FAIL", g_num, name.c_str());
    if (!ok && !detail.empty()) line += L"   [" + detail + L"]";
    printf("%s\n", WToUtf8(line).c_str());
    fflush(stdout);
    if (ok) g_pass++; else g_fail++;
}

static wstring Num(double v) { return FormatNum(v, 2); }

struct Fixture {
    Db db;
    wstring err;
    wstring msg;

    bool open() {
        err.clear();
        msg.clear();
        if (!db.Open(L":memory:", err, msg)) {
            printf("cannot open the in-memory database: %s\n", WToUtf8(err).c_str());
            return false;
        }
        return true;
    }

    wstring Equip(const wchar_t* name) {
        wstring id;
        bool created = false;
        wstring er;
        biz::EnsureEquipment(db, name, id, created, er);
        return id;
    }

    biz::OrderInput Make(const wstring& equipId, const wchar_t* date, const wchar_t* type,
                         const wchar_t* status, double hours) {
        biz::OrderInput in;
        in.date = date;
        in.shift = L"صباحية A";
        in.status = status;
        in.equipmentId = equipId;
        in.workType = type;
        in.description = L"وصف تجريبي";
        in.hours = hours;
        return in;
    }
};

// 1) a stopped order must carry a reason, and a non-stopped one must not
static void T1_StopReason() {
    Fixture f;
    if (!f.open()) { Check(false, L"1) فتح قاعدة الاختبار"); return; }
    wstring eq = f.Equip(L"المحول الرئيسى للوحدة 6");
    biz::OrderInput stopped = f.Make(eq, L"2026-12-22", kTypeCorrective, kStatusStopped, 2);
    bool noReason = biz::SaveOrder(f.db, stopped, f.err, f.msg);
    wstring firstMsg = f.msg;
    biz::OrderInput withReason = f.Make(eq, L"2026-12-22", kTypeCorrective, kStatusStopped, 2);
    withReason.stopReason = L"انتظار قطعة غيار";
    bool accepted = biz::SaveOrder(f.db, withReason, f.err, f.msg);
    WorkOrder saved;
    bool found = false;
    f.db.GetOrder(withReason.id, saved, found, f.err);
    biz::OrderInput done = f.Make(eq, L"2026-12-22", kTypePreventive, kStatusDone, 1);
    done.stopReason = L"سبب مش المفروض يتخزن";
    bool doneOk = biz::SaveOrder(f.db, done, f.err, f.msg);
    WorkOrder doneRow;
    bool doneFound = false;
    f.db.GetOrder(done.id, doneRow, doneFound, f.err);
    Check(!noReason && firstMsg.find(L"سبب التوقف") != wstring::npos && accepted && found &&
          saved.stopReason == L"انتظار قطعة غيار" && doneOk && doneFound && doneRow.stopReason.empty(),
          L"1) «متوقف» بدون سبب مرفوض، وبسببه مقبول، و«مكتمل» بيتشال منه السبب",
          Fmt(L"noReason=%d msg=%ls accepted=%d stored=%ls doneStopEmpty=%d", (int)noReason,
              firstMsg.c_str(), (int)accepted, saved.stopReason.c_str(), (int)doneRow.stopReason.empty()));
}

// 2) work order numbers are generated, sequential and never repeat
static void T2_NumbersUnique() {
    Fixture f;
    if (!f.open()) { Check(false, L"2) فتح قاعدة الاختبار"); return; }
    wstring eq = f.Equip(L"GCB 6");
    vector<wstring> numbers;
    for (int i = 0; i < 5; i++) {
        biz::OrderInput in = f.Make(eq, L"2026-12-22", kTypeInspection, kStatusDone, 1);
        if (!biz::SaveOrder(f.db, in, f.err, f.msg)) break;
        numbers.push_back(in.number);
    }
    bool unique = true;
    for (size_t i = 0; i < numbers.size(); i++) {
        for (size_t k = i + 1; k < numbers.size(); k++) if (numbers[i] == numbers[k]) unique = false;
    }
    bool sequential = numbers.size() == 5 && numbers[0] == L"WO-0001" && numbers[4] == L"WO-0005";
    Check(unique && sequential,
          L"2) أرقام الأعمال بتتولد متسلسلة WO-0001..WO-0005 من غير تكرار",
          Fmt(L"count=%d first=%ls last=%ls unique=%d", (int)numbers.size(),
              numbers.empty() ? L"" : numbers[0].c_str(),
              numbers.empty() ? L"" : numbers.back().c_str(), (int)unique));
}

// 3) a deleted number is never handed out again
static void T3_NumberNotReused() {
    Fixture f;
    if (!f.open()) { Check(false, L"3) فتح قاعدة الاختبار"); return; }
    wstring eq = f.Equip(L"GCB 7");
    biz::OrderInput a = f.Make(eq, L"2026-12-22", kTypeTest, kStatusDone, 1);
    bool okA = biz::SaveOrder(f.db, a, f.err, f.msg);
    wstring numberA = a.number;
    bool del = biz::DeleteOrder(f.db, a.id, f.err, f.msg);
    biz::OrderInput b = f.Make(eq, L"2026-12-22", kTypeTest, kStatusDone, 1);
    bool okB = biz::SaveOrder(f.db, b, f.err, f.msg);
    Check(okA && del && okB && b.number != numberA,
          L"3) رقم العمل المحذوف مش بيتعاد استخدامه في عمل جديد",
          Fmt(L"a=%ls b=%ls", numberA.c_str(), b.number.c_str()));
}

// 4) delete -> trash -> restore
static void T4_TrashAndRestore() {
    Fixture f;
    if (!f.open()) { Check(false, L"4) فتح قاعدة الاختبار"); return; }
    wstring eq = f.Equip(L"محول الخدمات");
    biz::OrderInput in = f.Make(eq, L"2026-12-22", kTypePreventive, kStatusDone, 3);
    bool saved = biz::SaveOrder(f.db, in, f.err, f.msg);
    bool del = biz::DeleteOrder(f.db, in.id, f.err, f.msg);
    vector<WorkOrder> live, trash;
    f.db.LoadOrders(L"", L"", L"", L"", L"", L"", L"", false, live, f.err);
    f.db.LoadOrders(L"", L"", L"", L"", L"", L"", L"", true, trash, f.err);
    bool restore = biz::RestoreOrder(f.db, in.id, f.err, f.msg);
    vector<WorkOrder> after;
    f.db.LoadOrders(L"", L"", L"", L"", L"", L"", L"", false, after, f.err);
    Check(saved && del && live.empty() && trash.size() == 1 && restore && after.size() == 1,
          L"4) الحذف بينقل العمل للمحذوفات، والاسترجاع بيرجّعه للسجل",
          Fmt(L"saved=%d del=%d live=%d trash=%d restore=%d after=%d", (int)saved, (int)del,
              (int)live.size(), (int)trash.size(), (int)restore, (int)after.size()));
}

// 5) every date shows its weekday
static void T5_WeekdayWithDate() {
    bool a = DateWithDay(L"2026-12-22") == L"2026-12-22 (الثلاثاء)";
    bool b = DateWithDay(L"2026-12-18") == L"2026-12-18 (الجمعة)";
    bool c = DateWithDay(L"2027-01-01") == L"2027-01-01 (الجمعة)";
    bool d = DateWithDay(L"2026-06-01") == L"2026-06-01 (الاثنين)";
    Check(a && b && c && d, L"5) اسم اليوم بيظهر مع أي تاريخ في الصيغة الموحّدة «2026-12-22 (الثلاثاء)»",
          Fmt(L"%ls | %ls | %ls | %ls", DateWithDay(L"2026-12-22").c_str(), DateWithDay(L"2026-12-18").c_str(),
              DateWithDay(L"2027-01-01").c_str(), DateWithDay(L"2026-06-01").c_str()));
}

// 6) a day with work cannot be marked as a holiday / emergency
static void T6_DayNoWork() {
    Fixture f;
    if (!f.open()) { Check(false, L"6) فتح قاعدة الاختبار"); return; }
    wstring eq = f.Equip(L"دائرة كفر الزيات 1");
    bool emptyOk = biz::MarkDayNoWork(f.db, L"2026-12-21", kDayEmergency, f.err, f.msg);
    DayNote note;
    f.db.GetDayNote(L"2026-12-21", note, f.err);
    biz::OrderInput in = f.Make(eq, L"2026-12-22", kTypeCorrective, kStatusDone, 2);
    biz::SaveOrder(f.db, in, f.err, f.msg);
    bool busyRefused = !biz::MarkDayNoWork(f.db, L"2026-12-22", kDayHoliday, f.err, f.msg);
    Check(emptyOk && note.exists && note.kind == kDayEmergency && busyRefused,
          L"6) اليوم الفاضي بيتسجل «طوارئ/عطلة»، واليوم اللي فيه أعمال بيترفض",
          Fmt(L"emptyOk=%d note=%ls busyRefused=%d msg=%ls", (int)emptyOk, note.kind.c_str(),
              (int)busyRefused, f.msg.c_str()));
}

// 7) a day recorded as a holiday shows up in the daily report
static void T7_ReportShowsDayNote() {
    Fixture f;
    if (!f.open()) { Check(false, L"7) فتح قاعدة الاختبار"); return; }
    biz::MarkDayNoWork(f.db, L"2026-12-21", kDayHoliday, f.err, f.msg);
    biz::ReportData data;
    bool built = biz::BuildDailyReport(f.db, L"2026-12-21", data, f.err);
    bool hasKind = data.rows.size() == 1 && data.rows[0].cells.size() > 3 &&
                   data.rows[0].cells[3] == kDayHoliday;
    Check(built && hasKind && data.footer.find(L"عطلة") != wstring::npos,
          L"7) التقرير اليومي بيوضّح إن اليوم متسجل عطلة (مفيش صفوف أعمال)",
          Fmt(L"rows=%d footer=%ls", (int)data.rows.size(), data.footer.c_str()));
}

// 8) an unknown equipment name is added once and then reused
static void T8_EquipmentAutoAdd() {
    Fixture f;
    if (!f.open()) { Check(false, L"8) فتح قاعدة الاختبار"); return; }
    wstring id1, id2;
    bool created1 = false, created2 = false;
    biz::EnsureEquipment(f.db, L"محول اختبار جديد", id1, created1, f.err);
    biz::EnsureEquipment(f.db, L"محول اختبار جديد", id2, created2, f.err);
    vector<Equipment> all;
    f.db.LoadEquipment(all, f.err);
    int matches = 0;
    for (size_t i = 0; i < all.size(); i++) if (all[i].name == L"محول اختبار جديد") matches++;
    Check(created1 && !created2 && id1 == id2 && matches == 1,
          L"8) المعدة الجديدة بتتضاف مرة واحدة وبتترجع بنفس المعرف بعد كده",
          Fmt(L"created1=%d created2=%d same=%d matches=%d", (int)created1, (int)created2,
              (int)(id1 == id2), matches));
}

// 9) editing keeps the number and stores the old value, hidden from the interface
static void T9_EditKeepsHistory() {
    Fixture f;
    if (!f.open()) { Check(false, L"9) فتح قاعدة الاختبار"); return; }
    wstring eq = f.Equip(L"محول الربط 1");
    biz::OrderInput in = f.Make(eq, L"2026-12-22", kTypePreventive, kStatusRunning, 2);
    bool saved = biz::SaveOrder(f.db, in, f.err, f.msg);
    wstring number = in.number;
    biz::OrderInput edit;
    edit.id = in.id;
    edit.date = L"2026-12-23";
    edit.shift = L"ليلية";
    edit.status = kStatusDone;
    edit.equipmentId = eq;
    edit.workType = kTypePreventive;
    edit.description = L"وصف بعد التعديل";
    edit.hours = 6;
    bool edited = biz::SaveOrder(f.db, edit, f.err, f.msg);
    WorkOrder row;
    bool found = false;
    f.db.GetOrder(in.id, row, found, f.err);
    vector<ChangeRec> changes;
    f.db.LoadChanges(in.id, changes, f.err);
    bool hasStatus = false, hasDate = false;
    for (size_t i = 0; i < changes.size(); i++) {
        if (changes[i].field == L"الحالة" && changes[i].oldValue == kStatusRunning &&
            changes[i].newValue == kStatusDone) hasStatus = true;
        if (changes[i].field == L"التاريخ" && changes[i].oldValue == L"2026-12-22" &&
            changes[i].newValue == L"2026-12-23") hasDate = true;
    }
    Check(saved && edited && found && row.number == number && row.date == L"2026-12-23" &&
          hasStatus && hasDate && !changes.empty(),
          L"9) التعديل بيحفظ الرقم ويسجّل القيمة القديمة ووقت التعديل (مخفي عن الشاشة)",
          Fmt(L"saved=%d edited=%d number=%ls date=%ls changes=%d status=%d dateChange=%d",
              (int)saved, (int)edited, row.number.c_str(), row.date.c_str(), (int)changes.size(),
              (int)hasStatus, (int)hasDate));
}

// 10) impossible hours are refused
static void T10_HoursRange() {
    Fixture f;
    if (!f.open()) { Check(false, L"10) فتح قاعدة الاختبار"); return; }
    wstring eq = f.Equip(L"محول الربط 2");
    biz::OrderInput big = f.Make(eq, L"2026-12-22", kTypeTest, kStatusDone, 25);
    bool bigRefused = !biz::SaveOrder(f.db, big, f.err, f.msg);
    biz::OrderInput neg = f.Make(eq, L"2026-12-22", kTypeTest, kStatusDone, -1);
    bool negRefused = !biz::SaveOrder(f.db, neg, f.err, f.msg);
    biz::OrderInput ok = f.Make(eq, L"2026-12-22", kTypeTest, kStatusDone, 8);
    bool okSaved = biz::SaveOrder(f.db, ok, f.err, f.msg);
    Check(bigRefused && negRefused && okSaved,
          L"10) المدة 25 ساعة أو سالبة مرفوضة، و8 ساعات مقبولة", f.msg);
}

// 11) the required fields are enforced
static void T11_RequiredFields() {
    Fixture f;
    if (!f.open()) { Check(false, L"11) فتح قاعدة الاختبار"); return; }
    wstring eq = f.Equip(L"دائرة غرب دمياط");
    biz::OrderInput noEquip = f.Make(L"", L"2026-12-22", kTypePreventive, kStatusDone, 1);
    bool equipRefused = !biz::SaveOrder(f.db, noEquip, f.err, f.msg);
    biz::OrderInput noType = f.Make(eq, L"2026-12-22", L"", kStatusDone, 1);
    bool typeRefused = !biz::SaveOrder(f.db, noType, f.err, f.msg);
    biz::OrderInput noShift = f.Make(eq, L"2026-12-22", kTypePreventive, kStatusDone, 1);
    noShift.shift.clear();
    bool shiftRefused = !biz::SaveOrder(f.db, noShift, f.err, f.msg);
    biz::OrderInput badDate = f.Make(eq, L"22-12-2026", kTypePreventive, kStatusDone, 1);
    bool dateRefused = !biz::SaveOrder(f.db, badDate, f.err, f.msg);
    Check(equipRefused && typeRefused && shiftRefused && dateRefused,
          L"11) المعدة ونوع العمل والوردية والتاريخ مطلوبين",
          Fmt(L"equip=%d type=%d shift=%d date=%d", (int)equipRefused, (int)typeRefused,
              (int)shiftRefused, (int)dateRefused));
}

// 12) the day counters match the stored rows
static void T12_DayStats() {
    Fixture f;
    if (!f.open()) { Check(false, L"12) فتح قاعدة الاختبار"); return; }
    wstring eq = f.Equip(L"المحول المساعد للوحدة 7");
    const wchar_t* statuses[3] = { kStatusDone, kStatusRunning, kStatusStopped };
    for (int i = 0; i < 3; i++) {
        biz::OrderInput in = f.Make(eq, L"2026-12-22", kTypePreventive, statuses[i], 1);
        if (wstring(statuses[i]) == kStatusStopped) in.stopReason = L"سبب";
        biz::SaveOrder(f.db, in, f.err, f.msg);
    }
    DayStats st;
    f.db.GetDayStats(L"2026-12-22", st, f.err);
    Check(st.total == 3 && st.done == 1 && st.running == 1 && st.stopped == 1,
          L"12) كروت اليوم: 3 أعمال (1 مكتمل، 1 جارٍ، 1 متوقف)",
          Fmt(L"total=%d done=%d running=%d stopped=%d", st.total, st.done, st.running, st.stopped));
}

// 13) reopening an existing database file keeps every row
static void T13_ReopenKeepsData() {
    wchar_t tmp[MAX_PATH];
    if (!GetTempPathW(MAX_PATH, tmp)) { Check(false, L"13) مجلد مؤقت"); return; }
    wstring dir = JoinPath(wstring(tmp), L"wl_test_" + NewId());
    if (!EnsureFolder(dir)) { Check(false, L"13) إنشاء مجلد الاختبار"); return; }
    wstring path = JoinPath(dir, L"worklog.db");
    wstring err, notice;
    int ordersBefore = 0, equipBefore = 0;
    wstring number;
    {
        Db db;
        if (!db.Open(path, err, notice)) { Check(false, L"13) إنشاء قاعدة ملف", err); return; }
        wstring eqId;
        bool created = false;
        biz::EnsureEquipment(db, L"محول الرئيسى للوحدة 7", eqId, created, err);
        biz::OrderInput in;
        in.date = L"2026-12-22";
        in.shift = L"ليلية";
        in.status = kStatusDone;
        in.equipmentId = eqId;
        in.workType = kTypePreventive;
        in.description = L"سجل محفوظ";
        in.hours = 2;
        biz::SaveOrder(db, in, err, notice);
        number = in.number;
        db.CountRows("WorkOrders", ordersBefore, err);
        db.CountRows("Equipment", equipBefore, err);
        db.Close();
    }
    Db db2;
    wstring err2, notice2;
    if (!db2.Open(path, err2, notice2)) { Check(false, L"13) إعادة فتح القاعدة", err2); return; }
    int ordersAfter = 0, equipAfter = 0;
    db2.CountRows("WorkOrders", ordersAfter, err2);
    db2.CountRows("Equipment", equipAfter, err2);
    vector<WorkOrder> rows;
    db2.LoadOrders(L"", L"", L"", L"", L"", L"", L"", false, rows, err2);
    bool same = !rows.empty() && rows[0].number == number && rows[0].description == L"سجل محفوظ";
    bool equipSeeded = equipBefore >= 12;
    db2.Close();
    Check(ordersBefore == ordersAfter && equipBefore == equipAfter && same && equipSeeded,
          L"13) قاعدة موجودة: إعادة فتحها بتحفظ كل الأعمال وقائمة المعدات الـ12",
          Fmt(L"orders %d/%d equip %d/%d same=%d", ordersBefore, ordersAfter, equipBefore,
              equipAfter, (int)same));
}

// 14) a database held by another program (antivirus, a backup tool) must be
//     reported as busy, not as a missing equipment row
static void T14_BusyDatabase() {
    wchar_t tmp[MAX_PATH];
    if (!GetTempPathW(MAX_PATH, tmp)) { Check(false, L"14) مجلد مؤقت"); return; }
    wstring dir = JoinPath(wstring(tmp), L"wl_busy_" + NewId());
    if (!EnsureFolder(dir)) { Check(false, L"14) إنشاء مجلد الاختبار"); return; }
    wstring path = JoinPath(dir, L"worklog.db");
    wstring err, notice;
    Db db;
    if (!db.Open(path, err, notice)) { Check(false, L"14) إنشاء قاعدة ملف", err); return; }
    vector<Equipment> eq;
    db.LoadEquipment(eq, err);
    if (eq.empty()) { Check(false, L"14) قائمة المعدات"); db.Close(); return; }

    // another connection holds the file exclusively, the way a backup tool would
    sqlite3* other = nullptr;
    sqlite3_open(WToUtf8(path).c_str(), &other);
    sqlite3_exec(other, "PRAGMA busy_timeout=0; BEGIN EXCLUSIVE;", nullptr, nullptr, nullptr);

    biz::OrderInput in;
    in.date = L"2026-12-22";
    in.shift = L"ليلية";
    in.status = kStatusDone;
    in.equipmentId = eq[0].id;
    in.workType = kTypePreventive;
    in.description = L"محاولة حفظ والقاعدة مشغولة";
    in.hours = 1;
    wstring e2, m2;
    bool saved = biz::SaveOrder(db, in, e2, m2);

    sqlite3_exec(other, "ROLLBACK;", nullptr, nullptr, nullptr);
    sqlite3_close(other);
    db.Close();

    bool busyMessage = e2.find(L"مشغولة") != wstring::npos;
    bool wrongMessage = m2.find(L"المعدة غير موجودة") != wstring::npos;
    Check(!saved && busyMessage && !wrongMessage,
          L"14) قاعدة مشغولة: رسالة واضحة إن القاعدة مشغولة، مش «المعدة غير موجودة»",
          e2.empty() ? m2 : e2);
}

// 15) renaming a shift moves the saved orders with it, and a duplicate name is refused
static void T15_RenameShift() {
    Fixture f;
    if (!f.open()) return;
    wstring err;
    f.db.InsertShift(L"صباحية A", err);
    f.db.InsertShift(L"ليلية", err);
    wstring eq = f.Equip(L"محول اختبار الورديات");
    biz::OrderInput in = f.Make(eq, L"2026-12-22", kTypePreventive, kStatusDone, 2);
    in.shift = L"صباحية A";
    wstring se, sm;
    if (!biz::SaveOrder(f.db, in, se, sm)) { Check(false, L"15) تجهيز عمل على وردية", se); return; }

    bool renamed = f.db.RenameShift(L"صباحية A", L"صباحية B", err);
    vector<wstring> shifts;
    f.db.LoadShifts(shifts, err);
    bool hasNew = false, hasOld = false;
    for (size_t i = 0; i < shifts.size(); i++) {
        if (shifts[i] == L"صباحية B") hasNew = true;
        if (shifts[i] == L"صباحية A") hasOld = true;
    }
    vector<WorkOrder> rows;
    f.db.LoadOrders(L"2026-12-22", L"2026-12-22", L"", L"", L"", L"", L"", false, rows, err);
    bool orderMoved = rows.size() == 1 && rows[0].shift == L"صباحية B";
    Check(renamed && hasNew && !hasOld && orderMoved,
          L"15) تعديل اسم الوردية بيحدّث قائمة الورديات والأعمال القديمة مع بعض",
          err.empty() ? (rows.empty() ? wstring(L"no order") : rows[0].shift) : err);

    bool dupRefused = !f.db.RenameShift(L"صباحية B", L"ليلية", err);
    Check(dupRefused, L"15b) رفض تعديل وردية لاسم موجود بالفعل", err);
}

// 16) renaming an executor keeps the order links, and a duplicate name is refused
static void T16_RenameExecutor() {
    Fixture f;
    if (!f.open()) return;
    wstring err;
    Executor e;
    e.name = L"أحمد سامي";
    f.db.InsertExecutor(e, err);
    Executor e2;
    e2.name = L"كريم فؤاد";
    f.db.InsertExecutor(e2, err);
    wstring eq = f.Equip(L"محول اختبار المنفذين");
    biz::OrderInput in = f.Make(eq, L"2026-12-22", kTypePreventive, kStatusDone, 1);
    in.executorIds.push_back(e.id);
    wstring se, sm;
    if (!biz::SaveOrder(f.db, in, se, sm)) { Check(false, L"16) تجهيز عمل على منفذ", se); return; }

    bool renamed = f.db.RenameExecutor(e.id, L"أحمد سامي عبد الله", err);
    vector<Executor> list;
    f.db.LoadExecutors(list, err);
    bool found = false;
    for (size_t i = 0; i < list.size(); i++) {
        if (list[i].id == e.id && list[i].name == L"أحمد سامي عبد الله") found = true;
    }
    vector<wstring> ids, names;
    bool orderKeepsName = false;
    if (!renamed || !found) {
        Check(false, L"16) تعديل اسم المنفذ", err);
        return;
    }
    vector<WorkOrder> rows;
    f.db.LoadOrders(L"2026-12-22", L"2026-12-22", L"", L"", L"", L"", L"", false, rows, err);
    if (!rows.empty()) {
        f.db.OrderExecutors(rows[0].id, ids, names, err);
        orderKeepsName = names.size() == 1 && names[0] == L"أحمد سامي عبد الله";
    }
    Check(found && orderKeepsName, L"16) اسم المنفذ اتغيّر على الأعمال المسجلة",
          names.empty() ? wstring(L"no name") : names[0]);

    bool dupRefused = !f.db.RenameExecutor(e2.id, L"أحمد سامي عبد الله", err);
    Check(dupRefused, L"16b) رفض تعديل منفذ لاسم موجود بالفعل", err);
}

int main() {
    SetConsoleOutputCP(CP_UTF8);
    printf("Daily work log - rules tests\n");
    printf("===========================================================\n");
    T1_StopReason();
    T2_NumbersUnique();
    T3_NumberNotReused();
    T4_TrashAndRestore();
    T5_WeekdayWithDate();
    T6_DayNoWork();
    T7_ReportShowsDayNote();
    T8_EquipmentAutoAdd();
    T9_EditKeepsHistory();
    T10_HoursRange();
    T11_RequiredFields();
    T12_DayStats();
    T13_ReopenKeepsData();
    T14_BusyDatabase();
    T15_RenameShift();
    T16_RenameExecutor();
    printf("===========================================================\n");
    printf("passed: %d   failed: %d   total: %d\n", g_pass, g_fail, g_num);
    printf("%s\n", g_fail == 0 ? "ALL TESTS PASSED" : "TESTS FAILED");
    return g_fail == 0 ? 0 : 1;
}
