#include "business.h"

namespace {

bool Contains(const vector<wstring>& v, const wstring& s) {
    for (size_t i = 0; i < v.size(); i++) if (v[i] == s) return true;
    return false;
}

wstring Num(double v) { return FormatNum(v, 2); }

// Records the old value of every field that changed. Stored only: the interface
// never shows this history, by the user's explicit request.
bool LogChanges(Db& db, const WorkOrder& before, const biz::OrderInput& after,
                const wstring& newEquipmentName,
                const wstring& oldExecutors, const wstring& newExecutors, wstring& err) {
    struct Pair { const wchar_t* field; wstring a, b; };
    vector<Pair> pairs;
    Pair p1; p1.field = L"التاريخ"; p1.a = before.date; p1.b = after.date; pairs.push_back(p1);
    Pair p2; p2.field = L"الوردية"; p2.a = before.shift; p2.b = after.shift; pairs.push_back(p2);
    Pair p3; p3.field = L"الحالة"; p3.a = before.status; p3.b = after.status; pairs.push_back(p3);
    Pair p4; p4.field = L"المعدة"; p4.a = before.equipmentName; p4.b = newEquipmentName; pairs.push_back(p4);
    Pair p5; p5.field = L"نوع العمل"; p5.a = before.workType; p5.b = after.workType; pairs.push_back(p5);
    Pair p6; p6.field = L"وصف العمل"; p6.a = before.description; p6.b = after.description; pairs.push_back(p6);
    Pair p7; p7.field = L"سبب التوقف"; p7.a = before.stopReason; p7.b = after.stopReason; pairs.push_back(p7);
    Pair p8; p8.field = L"المدة بالساعات"; p8.a = Num(before.hours); p8.b = Num(after.hours); pairs.push_back(p8);
    Pair p9; p9.field = L"المنفذين"; p9.a = oldExecutors; p9.b = newExecutors; pairs.push_back(p9);
    for (size_t i = 0; i < pairs.size(); i++) {
        if (pairs[i].a == pairs[i].b) continue;
        if (!db.AddChange(before.id, pairs[i].field, pairs[i].a, pairs[i].b, err)) return false;
    }
    return true;
}

}  // namespace

wstring biz::SqlQuote(const wstring& v) {
    wstring out = L"'";
    for (size_t i = 0; i < v.size(); i++) {
        if (v[i] == L'\'') out += L"''";
        else out += v[i];
    }
    out += L"'";
    return out;
}

bool biz::EnsureEquipment(Db& db, const wstring& name, wstring& idOut, bool& created, wstring& err) {
    idOut.clear();
    created = false;
    Equipment found;
    bool exists = false;
    if (!db.EquipmentByName(name, found, exists, err)) return false;
    if (exists) { idOut = found.id; return true; }
    Equipment e;
    e.name = name;
    e.state = kEqRunning;
    int n = 0;
    if (!db.CountRows("Equipment", n, err)) return false;
    e.code = Fmt(L"EQ-%02d", n + 1);
    while (true) {
        bool taken = false;
        taken = db.EquipmentCodeTaken(e.code, L"", err);
        if (!taken) break;
        n++;
        e.code = Fmt(L"EQ-%02d", n + 1);
    }
    if (!db.InsertEquipment(e, err)) return false;
    idOut = e.id;
    created = true;
    return true;
}

bool biz::SaveOrder(Db& db, OrderInput& in, wstring& err, wstring& msg) {
    if (!IsIsoDate(in.date)) { msg = L"التاريخ غير صحيح."; return false; }
    if (in.equipmentId.empty()) { msg = L"اختر المعدة."; return false; }
    if (!Contains(AllStatuses(), in.status)) { msg = L"اختر حالة العمل."; return false; }
    if (!Contains(AllWorkTypes(), in.workType)) { msg = L"اختر نوع العمل."; return false; }
    if (in.shift.empty()) { msg = L"اختر الوردية."; return false; }
    if (in.hours < 0 || in.hours > 24) { msg = L"المدة بالساعات لازم تكون بين 0 و 24."; return false; }
    // سبب التوقف: مطلوب فقط لما الحالة تكون «متوقف»، وبيتمسح في أي حالة تانية
    if (in.status == kStatusStopped) {
        in.stopReason = Trim(in.stopReason);
        if (in.stopReason.empty()) { msg = L"اكتب سبب التوقف — الحالة «متوقف» بتطلب السبب."; return false; }
    } else {
        in.stopReason.clear();
    }
    Equipment eq;
    bool eqFound = false;
    if (!db.GetEquipment(in.equipmentId, eq, eqFound, err)) return false;
    if (!eqFound) { msg = L"المعدة غير موجودة في القائمة."; return false; }

    wstring txErr;
    if (!db.Begin(txErr)) { err = txErr; return false; }

    if (in.id.empty()) {
        WorkOrder o;
        o.date = in.date;
        o.shift = in.shift;
        o.status = in.status;
        o.equipmentId = in.equipmentId;
        o.workType = in.workType;
        o.description = in.description;
        o.stopReason = in.stopReason;
        o.hours = in.hours;
        if (!db.InsertOrder(o, err)) { db.Rollback(); return false; }
        in.id = o.id;
        in.number = o.number;
        if (!db.SetOrderExecutors(o.id, in.executorIds, err)) { db.Rollback(); return false; }
        wstring detail = Fmt(L"%s — %s — %s", o.number.c_str(), eq.name.c_str(), o.workType.c_str());
        if (!db.AddAudit(L"تسجيل عمل", detail, err)) { db.Rollback(); return false; }
        if (!db.Commit(txErr)) { err = txErr; db.Rollback(); return false; }
        msg = Fmt(L"تم تسجيل العمل %s", o.number.c_str());
        return true;
    }

    WorkOrder before;
    bool found = false;
    if (!db.GetOrder(in.id, before, found, err)) { db.Rollback(); return false; }
    if (!found) { db.Rollback(); msg = L"العمل غير موجود."; return false; }
    vector<wstring> oldIds, oldNames;
    if (!db.OrderExecutors(in.id, oldIds, oldNames, err)) { db.Rollback(); return false; }
    wstring oldExec;
    for (size_t i = 0; i < oldNames.size(); i++) {
        if (i) oldExec += L"، ";
        oldExec += oldNames[i];
    }
    vector<Executor> allExec;
    if (!db.LoadExecutors(allExec, err)) { db.Rollback(); return false; }
    vector<wstring> newNames;
    for (size_t i = 0; i < in.executorIds.size(); i++) {
        for (size_t j = 0; j < allExec.size(); j++) {
            if (allExec[j].id == in.executorIds[i]) { newNames.push_back(allExec[j].name); break; }
        }
    }
    wstring newExec;
    for (size_t i = 0; i < newNames.size(); i++) {
        if (i) newExec += L"، ";
        newExec += newNames[i];
    }

    WorkOrder o = before;
    o.date = in.date;
    o.shift = in.shift;
    o.status = in.status;
    o.equipmentId = in.equipmentId;
    o.workType = in.workType;
    o.description = in.description;
    o.stopReason = in.stopReason;
    o.hours = in.hours;
    if (!db.UpdateOrder(o, err)) { db.Rollback(); return false; }
    if (!db.SetOrderExecutors(in.id, in.executorIds, err)) { db.Rollback(); return false; }
    if (!LogChanges(db, before, in, eq.name, oldExec, newExec, err)) { db.Rollback(); return false; }
    wstring detail = Fmt(L"%s — %s", before.number.c_str(), eq.name.c_str());
    if (!db.AddAudit(L"تعديل عمل", detail, err)) { db.Rollback(); return false; }
    if (!db.Commit(txErr)) { err = txErr; db.Rollback(); return false; }
    in.number = before.number;
    msg = Fmt(L"تم تعديل العمل %s", before.number.c_str());
    return true;
}

bool biz::DeleteOrder(Db& db, const wstring& id, wstring& err, wstring& msg) {
    WorkOrder o;
    bool found = false;
    if (!db.GetOrder(id, o, found, err)) return false;
    if (!found) { msg = L"العمل غير موجود."; return false; }
    wstring txErr;
    if (!db.Begin(txErr)) { err = txErr; return false; }
    if (!db.SetOrderDeleted(id, true, err)) { db.Rollback(); return false; }
    if (!db.AddAudit(L"حذف عمل", o.number, err)) { db.Rollback(); return false; }
    if (!db.Commit(txErr)) { err = txErr; db.Rollback(); return false; }
    msg = Fmt(L"تم نقل العمل %s إلى المحذوفات", o.number.c_str());
    return true;
}

bool biz::RestoreOrder(Db& db, const wstring& id, wstring& err, wstring& msg) {
    WorkOrder o;
    bool found = false;
    if (!db.GetOrder(id, o, found, err)) return false;
    if (!found) { msg = L"العمل غير موجود."; return false; }
    wstring txErr;
    if (!db.Begin(txErr)) { err = txErr; return false; }
    if (!db.SetOrderDeleted(id, false, err)) { db.Rollback(); return false; }
    if (!db.AddAudit(L"استرجاع عمل", o.number, err)) { db.Rollback(); return false; }
    if (!db.Commit(txErr)) { err = txErr; db.Rollback(); return false; }
    msg = Fmt(L"تم استرجاع العمل %s", o.number.c_str());
    return true;
}

bool biz::MarkDayNoWork(Db& db, const wstring& date, const wstring& kind, wstring& err, wstring& msg) {
    if (!IsIsoDate(date)) { msg = L"التاريخ غير صحيح."; return false; }
    if (!Contains(AllDayKinds(), kind)) { msg = L"اختر طوارئ أو عطلة."; return false; }
    vector<wstring> numbers;
    if (!db.OrderNumbersForDate(date, numbers, err)) return false;
    if (!numbers.empty()) {
        msg = Fmt(L"اليوم %s فيه %d عمل مسجّل — متسجلش كيوم بلا أعمال.", date.c_str(), (int)numbers.size());
        return false;
    }
    DayNote n;
    n.date = date;
    n.kind = kind;
    if (!db.SetDayNote(n, err)) return false;
    if (!db.AddAudit(L"يوم بلا أعمال", Fmt(L"%s — %s", date.c_str(), kind.c_str()), err)) return false;
    msg = Fmt(L"تم تسجيل يوم %s كـ«%s»", date.c_str(), kind.c_str());
    return true;
}

bool biz::ClearDayNoWork(Db& db, const wstring& date, wstring& err, wstring& msg) {
    if (!db.ClearDayNote(date, err)) return false;
    if (!db.AddAudit(L"إلغاء يوم بلا أعمال", date, err)) return false;
    msg = L"تم إلغاء تسجيل اليوم كيوم بلا أعمال.";
    return true;
}
