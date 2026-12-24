#include "ui.h"

using namespace Gdiplus;

namespace ui {

// ---------------- data loading ----------------
void LoadAllLists() {
    App& a = A();
    wstring err;
    if (!a.db.LoadEquipment(a.equipment, err)) { SetStatus(err); }
    if (!a.db.LoadExecutors(a.executors, err)) { SetStatus(err); }
    if (!a.db.LoadShifts(a.shifts, err)) { SetStatus(err); }
    if (a.formShift.empty() && !a.shifts.empty()) a.formShift = a.shifts[0];
}

void LoadHome() {
    App& a = A();
    wstring err;
    if (!a.db.LoadOrders(a.homeDate, a.homeDate, L"", L"", L"", L"", L"", false, a.homeOrders, err)) {
        SetStatus(err);
        return;
    }
    if (!a.db.GetDayStats(a.homeDate, a.homeStats, err)) SetStatus(err);
    if (!a.db.GetDayNote(a.homeDate, a.homeNote, err)) SetStatus(err);
}

void LoadLog() {
    App& a = A();
    wstring err;
    if (!a.db.LoadOrders(a.logFrom, a.logTo, a.logEquipId, a.logType, a.logStatus, a.logExecId,
                         a.logSearch, a.logTrash, a.logRows, err)) {
        SetStatus(err);
        return;
    }
    a.logPage = 0;
    a.logSel = -1;
    a.table.scroll = 0;
}

void LoadEquipmentList() {
    App& a = A();
    wstring err;
    a.eqHistory.clear();
    a.eqHistoryCount = 0;
    a.eqLastWork.clear();
    a.eqLastTest.clear();
    if (a.eqId.empty()) {
        if (!a.equipment.empty()) a.eqId = a.equipment[0].id;
    }
    bool found = false;
    if (!a.db.GetEquipment(a.eqId, a.eqCard, found, err)) { SetStatus(err); return; }
    if (!found) return;
    if (!a.db.LoadOrders(L"", L"", a.eqId, L"", L"", L"", L"", false, a.eqHistory, err)) {
        SetStatus(err);
        return;
    }
    a.eqHistoryCount = (int)a.eqHistory.size();
    if (!a.eqHistory.empty()) a.eqLastWork = a.eqHistory[0].date;
    for (size_t i = 0; i < a.eqHistory.size(); i++) {
        if (a.eqHistory[i].workType == kTypeTest) {
            a.eqLastTest = a.eqHistory[i].date;
            break;
        }
    }
}

void LoadSettings() {
    App& a = A();
    wstring err;
    LoadAllLists();
    a.countEquipment = (int)a.equipment.size();
    a.countExecutors = (int)a.executors.size();
    if (a.setEqTable.sel >= (int)a.equipment.size()) a.setEqTable.sel = -1;
    if (a.setExecTable.sel >= (int)a.executors.size()) a.setExecTable.sel = -1;
    if (a.setShiftTable.sel >= (int)a.shifts.size()) a.setShiftTable.sel = -1;
    if (!a.db.CountRows("WorkOrders", a.countOrders, err)) SetStatus(err);
    if (!a.db.LoadAudit(30, a.audit, err)) SetStatus(err);
}

void LoadReport() {
    App& a = A();
    wstring err;
    if (!biz::BuildDailyReport(a.db, a.repDate, a.report, err)) SetStatus(err);
}

void LoadReports() { LoadReport(); }

void LoadAudit() {
    App& a = A();
    wstring err;
    a.db.LoadAudit(30, a.audit, err);
}

// ---------------- field changes ----------------
void OnFieldChanged(int id) {
    App& a = A();
    wstring v = FieldValue(id);
    if (id == ID_HOME_DATE) {
        if (IsIsoDate(v) && v != a.homeDate) {
            a.homeDate = v;
            LoadHome();
            LayoutScreen(SC_HOME);
            InvalidateRect(a.hwnd, nullptr, FALSE);
        }
    } else if (id == ID_NEW_DATE) {
        if (IsIsoDate(v) && v != a.formDate) {
            a.formDate = v;
            LayoutScreen(SC_NEW);
            InvalidateRect(a.hwnd, nullptr, FALSE);
        }
    } else if (id == ID_LOG_FROM) {
        if (IsIsoDate(v) && v != a.logFrom) { a.logFrom = v; LoadLog(); InvalidateRect(a.hwnd, nullptr, FALSE); }
    } else if (id == ID_LOG_TO) {
        if (IsIsoDate(v) && v != a.logTo) { a.logTo = v; LoadLog(); InvalidateRect(a.hwnd, nullptr, FALSE); }
    } else if (id == ID_LOG_SEARCH) {
        a.logSearch = v;
        LoadLog();
        InvalidateRect(a.hwnd, nullptr, FALSE);
    } else if (id == ID_REP_DATE) {
        if (IsIsoDate(v) && v != a.repDate) {
            a.repDate = v;
            LoadReport();
            LayoutScreen(SC_REPORTS);
            InvalidateRect(a.hwnd, nullptr, FALSE);
        }
    } else if (id == ID_NEW_HOURS) {
        a.formHours = v;
    } else if (id == ID_NEW_DESC) {
        a.formDesc = v;
    } else if (id == ID_NEW_STOP) {
        a.formStop = v;
    }
}

// ---------------- dropdowns: one source of truth ----------------
// Every list on every screen is described once here. The popup shows
// DropdownItems(id), the field shows DropdownLabel(id), and a choice always goes
// through ApplyChoice -> RefreshChoice, so the value is visible the moment it is
// picked (before, two form lists only repainted, and the log filters showed a
// hard-coded «كل الحالات» no matter what was chosen).

vector<wstring> DropdownItems(int id) {
    App& a = A();
    vector<wstring> items;
    switch (id) {
    case ID_NEW_SHIFT:
        items = a.shifts;
        if (items.empty()) items.push_back(L"صباحية A");
        break;
    case ID_NEW_STATUS:
        items = AllStatuses();
        break;
    case ID_NEW_TYPE:
        items = AllWorkTypes();
        break;
    case ID_NEW_EQUIP:
        for (size_t i = 0; i < a.equipment.size(); i++) items.push_back(a.equipment[i].name);
        items.push_back(L"➕ معدة أخرى (اكتب اسمها)…");
        break;
    case ID_LOG_EQUIP:
        items.push_back(L"كل المعدات");
        for (size_t i = 0; i < a.equipment.size(); i++) items.push_back(a.equipment[i].name);
        break;
    case ID_LOG_TYPE: {
        items.push_back(L"كل الأنواع");
        vector<wstring> t = AllWorkTypes();
        for (size_t i = 0; i < t.size(); i++) items.push_back(t[i]);
        break;
    }
    case ID_LOG_STATUS: {
        items.push_back(L"كل الحالات");
        vector<wstring> st = AllStatuses();
        for (size_t i = 0; i < st.size(); i++) items.push_back(st[i]);
        break;
    }
    case ID_LOG_EXEC:
        items.push_back(L"كل المنفذين");
        for (size_t i = 0; i < a.executors.size(); i++) items.push_back(a.executors[i].name);
        break;
    case ID_EQ_PICK:
        for (size_t i = 0; i < a.equipment.size(); i++) {
            items.push_back(a.equipment[i].code + L" — " + a.equipment[i].name);
        }
        break;
    }
    return items;
}

wstring DropdownLabel(int id) {
    App& a = A();
    switch (id) {
    case ID_NEW_SHIFT: return a.formShift.empty() ? wstring(L"اختر الوردية") : a.formShift;
    case ID_NEW_TYPE: return a.formType.empty() ? wstring(L"اختر نوع العمل") : a.formType;
    case ID_NEW_STATUS: return a.formStatus.empty() ? wstring(L"اختر الحالة") : a.formStatus;
    case ID_NEW_EQUIP: {
        for (size_t i = 0; i < a.equipment.size(); i++) {
            if (a.equipment[i].id == a.formEquipmentId) return a.equipment[i].name;
        }
        return L"اختر المعدة";
    }
    case ID_LOG_EQUIP: {
        for (size_t i = 0; i < a.equipment.size(); i++) {
            if (a.equipment[i].id == a.logEquipId) return a.equipment[i].name;
        }
        return L"كل المعدات";
    }
    case ID_LOG_TYPE: return a.logType.empty() ? wstring(L"كل الأنواع") : a.logType;
    case ID_LOG_STATUS: return a.logStatus.empty() ? wstring(L"كل الحالات") : a.logStatus;
    case ID_LOG_EXEC: {
        for (size_t i = 0; i < a.executors.size(); i++) {
            if (a.executors[i].id == a.logExecId) return a.executors[i].name;
        }
        return L"كل المنفذين";
    }
    case ID_EQ_PICK: {
        for (size_t i = 0; i < a.equipment.size(); i++) {
            if (a.equipment[i].id == a.eqId) {
                return a.equipment[i].code + L" — " + a.equipment[i].name;
            }
        }
        return L"اختر المعدة";
    }
    }
    return wstring();
}

void RefreshChoice() {
    App& a = A();
    LayoutScreen(a.screen);
    if (a.hwnd) InvalidateRect(a.hwnd, nullptr, FALSE);
}

void ApplyChoice(int id, int idx) {
    App& a = A();
    vector<wstring> items = DropdownItems(id);
    if (idx < 0 || idx >= (int)items.size()) return;
    switch (id) {
    case ID_NEW_SHIFT:
        a.formShift = items[idx];
        break;
    case ID_NEW_STATUS:
        a.formStatus = items[idx];
        if (a.formStatus != kStatusStopped) a.formStop.clear();
        break;
    case ID_NEW_TYPE:
        a.formType = items[idx];
        break;
    case ID_NEW_EQUIP: {
        if (idx < (int)a.equipment.size()) {
            a.formEquipmentId = a.equipment[idx].id;
            break;
        }
        wstring name;
        if (!ShowInputBox(a.hwnd, L"اسم المعدة الجديدة", name)) return;
        name = Trim(name);
        if (name.empty()) return;
        if (!AskBox(L"المعدة «" + name + L"» مش في القائمة. أضيفها وأحفظها؟")) return;
        wstring err, newId;
        bool created = false;
        if (!biz::EnsureEquipment(a.db, name, newId, created, err)) { ErrorBox(err); return; }
        a.formEquipmentId = newId;
        LoadAllLists();
        a.db.AddAudit(L"إضافة معدة", name, err);
        break;
    }
    case ID_LOG_EQUIP:
        a.logEquipId = (idx == 0) ? wstring() : a.equipment[idx - 1].id;
        LoadLog();
        break;
    case ID_LOG_TYPE:
        a.logType = (idx == 0) ? wstring() : items[idx];
        LoadLog();
        break;
    case ID_LOG_STATUS:
        a.logStatus = (idx == 0) ? wstring() : items[idx];
        LoadLog();
        break;
    case ID_LOG_EXEC:
        a.logExecId = (idx == 0) ? wstring() : a.executors[idx - 1].id;
        LoadLog();
        break;
    case ID_EQ_PICK:
        a.eqId = a.equipment[idx].id;
        LoadEquipmentList();
        break;
    default:
        break;
    }
    RefreshChoice();
}

// ---------------- settings selection ----------------
void SelectSettingsRow(int section, int row) {
    App& a = A();
    a.setFocus = section;
    if (section == 0) {
        a.setEqTable.sel = row;
        a.setExecTable.sel = -1;
        a.setShiftTable.sel = -1;
    } else if (section == 1) {
        a.setExecTable.sel = row;
        a.setEqTable.sel = -1;
        a.setShiftTable.sel = -1;
    } else {
        a.setShiftTable.sel = row;
        a.setEqTable.sel = -1;
        a.setExecTable.sel = -1;
    }
    if (a.hwnd) InvalidateRect(a.hwnd, nullptr, FALSE);
}

// ---------------- click handling ----------------
int HitTestId(int x, int y) {
    App& a = A();
    for (size_t i = 0; i < a.buttons.size(); i++) {
        if (a.buttons[i].enabled && a.buttons[i].r.Has(x, y)) return a.buttons[i].id;
    }
    return 0;
}

void OnClick(int x, int y, bool right) {
    App& a = A();
    (void)right;
    int tab = TabAt(x, y);
    if (tab >= 0) { Navigate(tab); return; }
    int hit = HitTestId(x, y);
    if (hit != 0) { RunCommand(hit); return; }
    // the settings screen has three lists of its own
    if (a.screen == SC_SETTINGS) {
        if (a.setEqTable.area.Has(x, y)) {
            int r = a.setEqTable.RowAt(x, y);
            if (r >= 0) SelectSettingsRow(0, r);
            return;
        }
        if (a.setExecTable.area.Has(x, y)) {
            int r = a.setExecTable.RowAt(x, y);
            if (r >= 0) SelectSettingsRow(1, r);
            return;
        }
        if (a.setShiftTable.area.Has(x, y)) {
            int r = a.setShiftTable.RowAt(x, y);
            if (r >= 0) SelectSettingsRow(2, r);
            return;
        }
        return;
    }
    int row = a.table.RowAt(x, y);
    if (row < 0) return;
    if (a.screen == SC_HOME) {
        if (row < (int)a.homeOrders.size()) {
            a.homeSel = row;
            InvalidateRect(a.hwnd, nullptr, FALSE);
        }
        return;
    }
    if (a.screen == SC_LOG) {
        if (row < (int)a.logRows.size()) {
            a.logSel = row;
            InvalidateRect(a.hwnd, nullptr, FALSE);
            // picking a row opens the full work card: description, stop reason,
            // executors, hours, machine, shift and date
            bool edit = false, del = false;
            wstring pickId = a.logRows[row].id, pickNumber = a.logRows[row].number;
            ShowOrderDetails(a.hwnd, a.logRows[row], edit, del);
            if (edit) ActEditSelectedOrder();
            else if (del) ActDeleteOrderById(pickId, pickNumber);
        }
        return;
    }
}

void OnDoubleClick(int x, int y) {
    App& a = A();
    if (a.screen == SC_HOME || a.screen == SC_LOG) {
        if (a.table.RowAt(x, y) >= 0) ActEditSelectedOrder();
    }
}

void OnMouseMove(int x, int y) {
    App& a = A();
    int hot = -1;
    for (size_t i = 0; i < a.buttons.size(); i++) {
        if (a.buttons[i].enabled && a.buttons[i].r.Has(x, y)) { hot = a.buttons[i].id; break; }
    }
    if (a.screen == SC_SETTINGS) {
        int h0 = a.setEqTable.RowAt(x, y);
        int h1 = a.setExecTable.RowAt(x, y);
        int h2 = a.setShiftTable.RowAt(x, y);
        if (h0 != a.setEqTable.hover || h1 != a.setExecTable.hover || h2 != a.setShiftTable.hover) {
            a.setEqTable.hover = h0;
            a.setExecTable.hover = h1;
            a.setShiftTable.hover = h2;
            InvalidateRect(a.hwnd, nullptr, FALSE);
        }
        return;
    }
    int hover = a.table.RowAt(x, y);
    if (hot != a.hotButton || hover != a.table.hover) {
        a.hotButton = hot;
        a.table.hover = hover;
        InvalidateRect(a.hwnd, nullptr, FALSE);
    }
}

void OnWheel(int delta) {
    App& a = A();
    Table* t = &a.table;
    if (a.screen == SC_SETTINGS) {
        POINT p;
        GetCursorPos(&p);
        ScreenToClient(a.hwnd, &p);
        if (a.setEqTable.area.Has(p.x, p.y)) t = &a.setEqTable;
        else if (a.setExecTable.area.Has(p.x, p.y)) t = &a.setExecTable;
        else if (a.setShiftTable.area.Has(p.x, p.y)) t = &a.setShiftTable;
        else t = &a.setShiftTable;
    }
    int before = t->scroll;
    if (delta < 0) t->scroll += 3; else t->scroll -= 3;
    t->Clamp();
    if (t->scroll != before) InvalidateRect(a.hwnd, nullptr, FALSE);
}

// ---------------- actions ----------------
static void ResetForm() {
    App& a = A();
    a.formId.clear();
    a.formNumber.clear();
    a.formDate = TodayIso();
    a.formStatus = kStatusDone;
    a.formType = kTypePreventive;
    a.formDesc.clear();
    a.formStop.clear();
    a.formHours = L"0";
    a.formExecutors.clear();
    a.formPhotos.clear();
    if (!a.shifts.empty()) a.formShift = a.shifts[0];
}

void StartBlankOrder() {
    ResetForm();
}

void ActNewOrder() {
    App& a = A();
    ResetForm();
    // the work belongs to the day the user is looking at, not to the clock
    if (IsIsoDate(a.homeDate)) a.formDate = a.homeDate;
    a.formKeep = true;          // this navigation is intentional, do not reset again
    Navigate(SC_NEW);
    SetFieldValue(ID_NEW_HOURS, a.formHours);
    InvalidateRect(a.hwnd, nullptr, FALSE);
}

static void LoadOrderIntoForm(const WorkOrder& o) {
    App& a = A();
    a.formId = o.id;
    a.formNumber = o.number;
    a.formDate = o.date;
    a.formShift = o.shift;
    a.formStatus = o.status;
    a.formEquipmentId = o.equipmentId;
    a.formType = o.workType;
    a.formDesc = o.description;
    a.formStop = o.stopReason;
    a.formHours = FormatNum(o.hours, 2);
    a.formExecutors.clear();
    wstring err;
    vector<wstring> names;
    a.db.OrderExecutors(o.id, a.formExecutors, names, err);
    a.formPhotos.clear();
    a.db.LoadPhotos(o.id, a.formPhotos, err);
}

void ActEditSelectedOrder() {
    App& a = A();
    const WorkOrder* pick = nullptr;
    if (a.screen == SC_LOG && a.logSel >= 0 && a.logSel < (int)a.logRows.size()) pick = &a.logRows[a.logSel];
    else if (a.homeSel >= 0 && a.homeSel < (int)a.homeOrders.size()) pick = &a.homeOrders[a.homeSel];
    if (!pick) { ErrorBox(L"اختر عملاً من الجدول أولًا."); return; }
    if (pick->deleted) { ErrorBox(L"العمل ده في المحذوفات — استرجعه الأول."); return; }
    LoadOrderIntoForm(*pick);
    A().formKeep = true;        // the form now holds the order being edited
    Navigate(SC_NEW);
    SetFieldValue(ID_NEW_HOURS, a.formHours);
    SetFieldValue(ID_NEW_DESC, a.formDesc);
    SetFieldValue(ID_NEW_STOP, a.formStop);
    InvalidateRect(a.hwnd, nullptr, FALSE);
}

void ActClearForm() {
    App& a = A();
    wstring keepDate = a.formDate;      // entering a run of works on one day
    ResetForm();
    if (IsIsoDate(keepDate)) a.formDate = keepDate;
    a.formKeep = true;
    Navigate(SC_NEW);
    SetFieldValue(ID_NEW_HOURS, a.formHours);
    SetFieldValue(ID_NEW_DESC, L"");
    SetFieldValue(ID_NEW_STOP, L"");
    InvalidateRect(a.hwnd, nullptr, FALSE);
}

void ActSaveOrder() {
    App& a = A();
    biz::OrderInput in;
    in.id = a.formId;
    in.date = a.formDate;          // the date lives in the form state, not in a text field
    in.shift = a.formShift;
    in.status = a.formStatus;
    in.equipmentId = a.formEquipmentId;
    in.workType = a.formType;
    in.description = FieldValue(ID_NEW_DESC);
    in.stopReason = FieldValue(ID_NEW_STOP);
    in.hours = _wtof(FieldValue(ID_NEW_HOURS).c_str());
    in.executorIds = a.formExecutors;
    wstring err, msg;
    if (!biz::SaveOrder(a.db, in, err, msg)) { ErrorBox(err.empty() ? msg : err); return; }
    a.formId = in.id;
    a.formNumber = in.number;
    // photos picked before the order existed are attached now that it has an id
    for (size_t i = 0; i < a.formPhotos.size(); i++) {
        if (!a.formPhotos[i].orderId.empty()) continue;
        a.formPhotos[i].orderId = in.id;
        wstring perr;
        a.db.AddPhoto(a.formPhotos[i], perr);
    }
    LoadHome();
    LoadLog();
    LoadSettings();
    SetStatus(msg);
    InfoBox(msg);
    // the work is saved: leave a blank form behind, so opening the «تسجيل عمل»
    // tab starts a new work instead of reopening the one just saved
    ResetForm();
    Navigate(SC_HOME);
}

void ActDeleteSelectedOrder() {
    App& a = A();
    if (a.logSel < 0 || a.logSel >= (int)a.logRows.size()) { ErrorBox(L"اختر عملاً من السجل أولًا."); return; }
    WorkOrder o = a.logRows[a.logSel];
    if (!AskBox(L"نقل العمل " + o.number + L" إلى المحذوفات؟")) return;
    wstring err, msg;
    if (!biz::DeleteOrder(a.db, o.id, err, msg)) { ErrorBox(err.empty() ? msg : err); return; }
    a.logSel = -1;
    LoadLog();
    LoadHome();
    SetStatus(msg + L" — تقدر ترجعه من «المحذوفات» جوه سجل الأعمال");
    InvalidateRect(a.hwnd, nullptr, FALSE);
}

void ActDeleteOrderById(const wstring& id, const wstring& number) {
    App& a = A();
    if (!AskBox(L"نقل العمل " + number + L" إلى المحذوفات؟")) return;
    wstring err, msg;
    if (!biz::DeleteOrder(a.db, id, err, msg)) { ErrorBox(err.empty() ? msg : err); return; }
    a.homeSel = -1;
    a.logSel = -1;
    LoadHome();
    LoadLog();
    SetStatus(L"تم نقل العمل " + number + L" إلى المحذوفات — تقدر ترجعه من «المحذوفات» جوه سجل الأعمال");
    InvalidateRect(a.hwnd, nullptr, FALSE);
}

void ActDeleteSelectedHomeOrder() {
    App& a = A();
    if (a.homeSel < 0 || a.homeSel >= (int)a.homeOrders.size()) {
        ErrorBox(L"اختر عملاً من جدول اليوم أولًا.");
        return;
    }
    WorkOrder o = a.homeOrders[a.homeSel];
    if (!AskBox(L"نقل العمل " + o.number + L" إلى المحذوفات؟")) return;
    wstring err, msg;
    if (!biz::DeleteOrder(a.db, o.id, err, msg)) { ErrorBox(err.empty() ? msg : err); return; }
    a.homeSel = -1;
    a.logSel = -1;
    LoadHome();
    LoadLog();
    SetStatus(L"تم نقل العمل " + o.number + L" إلى المحذوفات — تقدر ترجعه من «المحذوفات» جوه سجل الأعمال");
    InvalidateRect(a.hwnd, nullptr, FALSE);
}

void ActRestoreSelectedOrder() {
    App& a = A();
    if (a.logSel < 0 || a.logSel >= (int)a.logRows.size()) { ErrorBox(L"اختر عملاً من المحذوفات أولًا."); return; }
    WorkOrder o = a.logRows[a.logSel];
    wstring err, msg;
    if (!biz::RestoreOrder(a.db, o.id, err, msg)) { ErrorBox(err.empty() ? msg : err); return; }
    a.logSel = -1;
    LoadLog();
    LoadHome();
    SetStatus(msg);
    InvalidateRect(a.hwnd, nullptr, FALSE);
}

void ActMarkDayNoWork() {
    App& a = A();
    vector<FormField> f;
    FormField f1;
    f1.id = 1;
    f1.label = L"نوع اليوم";
    f1.type = 1;
    f1.items = AllDayKinds();
    f1.value = kDayEmergency;
    f.push_back(f1);
    wstring errMsg;
    if (!ShowFormDialog(a.hwnd, L"لا يوجد أعمال", f, errMsg)) return;
    wstring kind = f[0].value;
    wstring err, msg;
    if (!biz::MarkDayNoWork(a.db, a.homeDate, kind, err, msg)) { ErrorBox(err.empty() ? msg : err); return; }
    LoadHome();
    SetStatus(msg);
    InvalidateRect(a.hwnd, nullptr, FALSE);
    InfoBox(msg);
}

// every print writes a brand new file: with one fixed name the browser kept
// showing the report it had opened before, never the one being printed now
static wstring WriteReportFile(const wstring& prefix, const wstring& html, wstring& err) {
    wstring folder = JoinPath(ExeFolder(), L"data");
    EnsureFolder(folder);
    wstring path = JoinPath(folder, prefix + L"-" + TimestampForFile() + L".html");
    std::string utf = WToUtf8(html);
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) { err = L"تعذر إنشاء ملف التقرير."; return wstring(); }
    DWORD written = 0;
    WriteFile(h, utf.data(), (DWORD)utf.size(), &written, nullptr);
    CloseHandle(h);
    // older reports of the same kind are of no use now
    WIN32_FIND_DATAW fd;
    HANDLE f = FindFirstFileW(JoinPath(folder, prefix + L"-*.html").c_str(), &fd);
    if (f != INVALID_HANDLE_VALUE) {
        do {
            wstring old = JoinPath(folder, fd.cFileName);
            if (old != path) DeleteFileW(old.c_str());
        } while (FindNextFileW(f, &fd));
        FindClose(f);
    }
    DeleteFileW(JoinPath(folder, L"report-daily.html").c_str());
    DeleteFileW(JoinPath(folder, L"report-log.html").c_str());
    return path;
}

static void ShowExportDone(const wstring& path) {
    if (AskBox(L"تم تصدير الملف:\n" + path + L"\n\nهل تفتحه الآن؟")) {
        wstring err;
        if (!biz::OpenInBrowser(path, err)) ErrorBox(err);
    }
}

static biz::ReportWork WorkToReportRow(Db& db, const WorkOrder& o) {
    biz::ReportWork w;
    w.number = o.number;
    w.date = DateWithDay(o.date);
    w.equipment = o.equipmentName;
    w.type = o.workType;
    w.status = o.status;
    w.shift = o.shift;
    w.hours = FormatNum(o.hours, 2);
    w.description = o.description;
    w.stopReason = o.stopReason;
    vector<wstring> ids, names;
    wstring err;
    if (db.OrderExecutors(o.id, ids, names, err)) {
        for (size_t i = 0; i < names.size(); i++) {
            if (i) w.executors += L"، ";
            w.executors += names[i];
        }
    }
    return w;
}

static void FillReportStats(biz::ReportDoc& doc, int total, int done, int running,
                            int stopped, double hours) {
    biz::ReportStat s1; s1.label = L"عدد الأعمال"; s1.value = FormatInt(total); doc.stats.push_back(s1);
    biz::ReportStat s2; s2.label = L"مكتملة"; s2.value = FormatInt(done); doc.stats.push_back(s2);
    biz::ReportStat s3; s3.label = L"جارٍ"; s3.value = FormatInt(running); doc.stats.push_back(s3);
    biz::ReportStat s4; s4.label = L"متوقفة"; s4.value = FormatInt(stopped); doc.stats.push_back(s4);
    biz::ReportStat s5; s5.label = L"إجمالي الساعات"; s5.value = FormatNum(hours, 2); doc.stats.push_back(s5);
}

void ActHomePrint() {
    App& a = A();
    biz::ReportDoc doc;
    wstring err;
    if (!biz::BuildDayWorkReport(a.db, a.homeDate, doc, err)) { ErrorBox(err); return; }
    wstring path = WriteReportFile(L"report-home", biz::BuildWorkReportHtml(doc), err);
    if (path.empty()) { ErrorBox(err); return; }
    if (!biz::OpenInBrowser(path, err)) ErrorBox(err);
}

void ActHomeCsv() {
    App& a = A();
    biz::ReportData data;
    wstring err;
    if (!biz::BuildDailyReport(a.db, a.homeDate, data, err)) { ErrorBox(err); return; }
    wstring path;
    if (!SaveFileDialog(a.hwnd, L"تصدير أعمال اليوم", L"work-" + a.homeDate + L".csv",
                        L"CSV Files\0*.csv\0All Files\0*.*\0", path)) return;
    if (!biz::ExportCsv(path, data, err)) { ErrorBox(err); return; }
    ShowExportDone(path);
}

void ActLogCsv() {
    App& a = A();
    biz::ReportData data;
    data.title = L"سجل الأعمال";
    data.subtitle = Fmt(L"من %s إلى %s", DateWithDay(a.logFrom).c_str(), DateWithDay(a.logTo).c_str());
    data.headers.push_back(L"رقم العمل");
    data.headers.push_back(L"التاريخ");
    data.headers.push_back(L"المعدة");
    data.headers.push_back(L"نوع العمل");
    data.headers.push_back(L"الحالة");
    data.headers.push_back(L"الوردية");
    data.headers.push_back(L"المدة");
    data.headers.push_back(L"الوصف");
    for (size_t i = 0; i < a.logRows.size(); i++) {
        WorkOrder& o = a.logRows[i];
        ReportRow r;
        r.cells.push_back(o.number);
        r.cells.push_back(DateWithDay(o.date));
        r.cells.push_back(o.equipmentName);
        r.cells.push_back(o.workType);
        r.cells.push_back(o.status);
        r.cells.push_back(o.shift);
        r.cells.push_back(FormatNum(o.hours, 2));
        r.cells.push_back(o.description);
        data.rows.push_back(r);
    }
    data.footer = Fmt(L"عدد السجلات: %d", (int)data.rows.size());
    wstring path;
    if (!SaveFileDialog(a.hwnd, L"تصدير السجل", L"work-log.csv",
                        L"CSV Files\0*.csv\0All Files\0*.*\0", path)) return;
    wstring err;
    if (!biz::ExportCsv(path, data, err)) { ErrorBox(err); return; }
    ShowExportDone(path);
}

static wstring LogFilterNote() {
    App& a = A();
    wstring s;
    if (!a.logEquipId.empty()) {
        for (size_t i = 0; i < a.equipment.size(); i++)
            if (a.equipment[i].id == a.logEquipId) s += L" — المعدة: " + a.equipment[i].name;
    }
    if (!a.logType.empty()) s += L" — نوع العمل: " + a.logType;
    if (!a.logStatus.empty()) s += L" — الحالة: " + a.logStatus;
    if (!a.logExecId.empty()) {
        for (size_t i = 0; i < a.executors.size(); i++)
            if (a.executors[i].id == a.logExecId) s += L" — المنفذ: " + a.executors[i].name;
    }
    if (!a.logSearch.empty()) s += L" — بحث: " + a.logSearch;
    if (a.logTrash) s += L" — المحذوفات فقط";
    return s;
}

static void BuildLogDoc(biz::ReportDoc& doc) {
    App& a = A();
    doc = biz::ReportDoc();
    doc.title = a.logTrash ? wstring(L"سجل الأعمال — المحذوفات") : wstring(L"سجل الأعمال");
    doc.subtitle = Fmt(L"من %s إلى %s", DateWithDay(a.logFrom).c_str(), DateWithDay(a.logTo).c_str())
                   + LogFilterNote();
    int done = 0, running = 0, stopped = 0;
    double hours = 0;
    for (size_t i = 0; i < a.logRows.size(); i++) {
        const WorkOrder& o = a.logRows[i];
        doc.works.push_back(WorkToReportRow(a.db, o));
        if (o.status == kStatusDone) done++;
        else if (o.status == kStatusRunning) running++;
        else if (o.status == kStatusStopped) stopped++;
        hours += o.hours;
    }
    FillReportStats(doc, (int)doc.works.size(), done, running, stopped, hours);
    if (doc.works.empty()) doc.note = L"لا توجد سجلات في الفترة أو الفلاتر المحددة.";
    doc.footer = L"سجل الأعمال اليومية — محطة أبوقير الجديدة · إدارة GIS";
}

void ActSavePdf() {
    App& a = A();
    biz::ReportDoc doc;
    wstring err;
    wstring date = a.homeDate;
    if (a.screen == SC_LOG) {
        BuildLogDoc(doc);
        date = a.logTo;
    } else if (a.screen == SC_REPORTS) {
        date = a.repDate;
        if (!biz::BuildDayWorkReport(a.db, date, doc, err)) { ErrorBox(err); return; }
    } else {
        if (!biz::BuildDayWorkReport(a.db, date, doc, err)) { ErrorBox(err); return; }
    }
    wstring name = L"report-" + date + L".pdf";
    wstring path;
    if (!SaveFileDialog(a.hwnd, L"حفظ التقرير PDF", name,
                        L"PDF Files\0*.pdf\0All Files\0*.*\0", path)) return;
    if (!WriteReportPdf(path, doc, err)) { ErrorBox(err); return; }
    ShowExportDone(path);
}

void ActLogPrint() {
    App& a = A();
    biz::ReportDoc doc;
    BuildLogDoc(doc);
    wstring err;
    wstring path = WriteReportFile(L"report-log", biz::BuildWorkReportHtml(doc), err);
    if (path.empty()) { ErrorBox(err); return; }
    if (!biz::OpenInBrowser(path, err)) ErrorBox(err);
}

void ActReportPrint() {
    App& a = A();
    biz::ReportDoc doc;
    wstring err;
    if (!biz::BuildDayWorkReport(a.db, a.repDate, doc, err)) { ErrorBox(err); return; }
    wstring path = WriteReportFile(L"report-day", biz::BuildWorkReportHtml(doc), err);
    if (path.empty()) { ErrorBox(err); return; }
    if (!biz::OpenInBrowser(path, err)) ErrorBox(err);
}

void ActReportCsv() {
    App& a = A();
    biz::ReportData data;
    wstring err;
    if (!biz::BuildDailyReport(a.db, a.repDate, data, err)) { ErrorBox(err); return; }
    wstring path;
    if (!SaveFileDialog(a.hwnd, L"تصدير التقرير", L"report-" + a.repDate + L".csv",
                        L"CSV Files\0*.csv\0All Files\0*.*\0", path)) return;
    if (!biz::ExportCsv(path, data, err)) { ErrorBox(err); return; }
    ShowExportDone(path);
}

void ActEquipmentAdd() {
    App& a = A();
    vector<FormField> f;
    const wchar_t* labels[8] = { L"الكود", L"الاسم", L"النوع", L"القدرة", L"الجهد",
                                 L"موقع التركيب", L"تاريخ التشغيل", L"الحالة" };
    int types[8] = { 0, 0, 0, 0, 0, 0, 2, 1 };
    for (int i = 0; i < 8; i++) {
        FormField ff;
        ff.id = i + 1;
        ff.label = labels[i];
        ff.type = types[i];
        if (i == 7) { ff.items = AllEquipmentStates(); ff.value = kEqRunning; }
        f.push_back(ff);
    }
    wstring errMsg;
    if (!ShowFormDialog(a.hwnd, L"إضافة معدة", f, errMsg)) return;
    Equipment e;
    e.code = Trim(f[0].value);
    e.name = Trim(f[1].value);
    e.type = Trim(f[2].value);
    e.power = Trim(f[3].value);
    e.voltage = Trim(f[4].value);
    e.location = Trim(f[5].value);
    e.commissionDate = Trim(f[6].value);
    e.state = f[7].value;
    if (e.name.empty()) { ErrorBox(L"اسم المعدة مطلوب."); return; }
    if (e.code.empty()) e.code = Fmt(L"EQ-%02d", (int)a.equipment.size() + 1);
    wstring err;
    if (a.db.EquipmentCodeTaken(e.code, L"", err)) { ErrorBox(L"الكود مستخدم بالفعل."); return; }
    if (!a.db.InsertEquipment(e, err)) { ErrorBox(err); return; }
    a.db.AddAudit(L"إضافة معدة", e.name, err);
    LoadSettings();
    SetStatus(L"تمت إضافة المعدة.");
    InvalidateRect(a.hwnd, nullptr, FALSE);
}

static wstring SelectedEquipmentId() {
    App& a = A();
    if (a.setEqTable.sel < 0 || a.setEqTable.sel >= (int)a.equipment.size()) return wstring();
    return a.equipment[a.setEqTable.sel].id;
}

void ActEquipmentEdit() {
    App& a = A();
    wstring eqId = SelectedEquipmentId();
    if (eqId.empty()) { ErrorBox(L"اختر صفًا من قائمة المعدات أولًا."); return; }
    Equipment cur;
    bool found = false;
    wstring err;
    if (!a.db.GetEquipment(eqId, cur, found, err) || !found) { ErrorBox(L"المعدة غير موجودة."); return; }
    vector<FormField> f;
    const wchar_t* labels[8] = { L"الكود", L"الاسم", L"النوع", L"القدرة", L"الجهد",
                                 L"موقع التركيب", L"تاريخ التشغيل", L"الحالة" };
    wstring values[8] = { cur.code, cur.name, cur.type, cur.power, cur.voltage, cur.location,
                          cur.commissionDate, cur.state };
    int types[8] = { 0, 0, 0, 0, 0, 0, 2, 1 };
    for (int i = 0; i < 8; i++) {
        FormField ff;
        ff.id = i + 1;
        ff.label = labels[i];
        ff.type = types[i];
        ff.value = values[i];
        if (i == 7) ff.items = AllEquipmentStates();
        f.push_back(ff);
    }
    wstring errMsg;
    if (!ShowFormDialog(a.hwnd, L"تعديل معدة", f, errMsg)) return;
    Equipment e = cur;
    e.code = Trim(f[0].value);
    e.name = Trim(f[1].value);
    e.type = Trim(f[2].value);
    e.power = Trim(f[3].value);
    e.voltage = Trim(f[4].value);
    e.location = Trim(f[5].value);
    e.commissionDate = Trim(f[6].value);
    e.state = f[7].value;
    if (a.db.EquipmentCodeTaken(e.code, e.id, err)) { ErrorBox(L"الكود مستخدم بالفعل."); return; }
    if (!a.db.UpdateEquipment(e, err)) { ErrorBox(err); return; }
    a.db.AddAudit(L"تعديل معدة", e.name, err);
    LoadSettings();
    LoadEquipmentList();
    SetStatus(L"تم تعديل المعدة.");
    InvalidateRect(a.hwnd, nullptr, FALSE);
}

void ActEquipmentDelete() {
    App& a = A();
    wstring eqId = SelectedEquipmentId();
    if (eqId.empty()) { ErrorBox(L"اختر صفًا من قائمة المعدات أولًا."); return; }
    Equipment cur;
    bool found = false;
    wstring err;
    if (!a.db.GetEquipment(eqId, cur, found, err) || !found) { ErrorBox(L"المعدة غير موجودة."); return; }
    if (!AskBox(L"حذف المعدة «" + cur.name + L"» من القائمة؟ الأعمال المسجلة عليها بتفضل زي ما هي.")) return;
    if (!a.db.DeleteEquipment(eqId, err)) { ErrorBox(err); return; }
    a.db.AddAudit(L"حذف معدة", cur.name, err);
    if (a.eqId == eqId) a.eqId.clear();
    a.setEqTable.sel = -1;
    LoadSettings();
    SetStatus(L"تم حذف المعدة من القائمة.");
    InvalidateRect(a.hwnd, nullptr, FALSE);
}

void ActExecutorAdd() {
    App& a = A();
    wstring name;
    if (!ShowInputBox(a.hwnd, L"اسم المنفذ", name)) return;
    name = Trim(name);
    if (name.empty()) return;
    wstring err;
    if (a.db.ExecutorNameTaken(name, L"", err)) { ErrorBox(L"الاسم موجود بالفعل."); return; }
    Executor e;
    e.name = name;
    if (!a.db.InsertExecutor(e, err)) { ErrorBox(err); return; }
    a.db.AddAudit(L"إضافة منفذ", name, err);
    LoadSettings();
    InvalidateRect(a.hwnd, nullptr, FALSE);
}

void ActExecutorEdit() {
    App& a = A();
    if (a.setExecTable.sel < 0 || a.setExecTable.sel >= (int)a.executors.size()) {
        ErrorBox(L"اختر صفًا من قائمة المنفذين أولًا.");
        return;
    }
    Executor cur = a.executors[a.setExecTable.sel];
    wstring name = cur.name;
    if (!ShowInputBox(a.hwnd, L"اسم المنفذ", name)) return;
    name = Trim(name);
    if (name.empty()) return;
    wstring err;
    if (a.db.ExecutorNameTaken(name, cur.id, err)) { ErrorBox(L"الاسم موجود بالفعل."); return; }
    if (!a.db.RenameExecutor(cur.id, name, err)) { ErrorBox(err); return; }
    a.db.AddAudit(L"تعديل منفذ", cur.name + L" ← " + name, err);
    LoadSettings();
    SetStatus(L"تم تعديل اسم المنفذ.");
    InvalidateRect(a.hwnd, nullptr, FALSE);
}

void ActExecutorDelete() {
    App& a = A();
    if (a.setExecTable.sel < 0 || a.setExecTable.sel >= (int)a.executors.size()) {
        ErrorBox(L"اختر صفًا من قائمة المنفذين أولًا.");
        return;
    }
    Executor cur = a.executors[a.setExecTable.sel];
    if (!AskBox(L"حذف المنفذ «" + cur.name + L"» من القائمة؟ اسمه بيفضل على الأعمال القديمة.")) return;
    wstring err;
    if (!a.db.DeleteExecutor(cur.id, err)) { ErrorBox(err); return; }
    a.db.AddAudit(L"حذف منفذ", cur.name, err);
    a.setExecTable.sel = -1;
    LoadSettings();
    SetStatus(L"تم حذف المنفذ من القائمة.");
    InvalidateRect(a.hwnd, nullptr, FALSE);
}

void ActShiftAdd() {
    App& a = A();
    wstring name;
    if (!ShowInputBox(a.hwnd, L"اسم الوردية", name)) return;
    name = Trim(name);
    if (name.empty()) return;
    wstring err;
    if (!a.db.InsertShift(name, err)) { ErrorBox(err); return; }
    a.db.AddAudit(L"إضافة وردية", name, err);
    LoadSettings();
    InvalidateRect(a.hwnd, nullptr, FALSE);
}

void ActShiftEdit() {
    App& a = A();
    if (a.setShiftTable.sel < 0 || a.setShiftTable.sel >= (int)a.shifts.size()) {
        ErrorBox(L"اختر صفًا من قائمة الورديات أولًا.");
        return;
    }
    wstring oldName = a.shifts[a.setShiftTable.sel];
    wstring name = oldName;
    if (!ShowInputBox(a.hwnd, L"اسم الوردية", name)) return;
    name = Trim(name);
    if (name.empty() || name == oldName) return;
    wstring err;
    if (!a.db.RenameShift(oldName, name, err)) { ErrorBox(err); return; }
    a.db.AddAudit(L"تعديل وردية", oldName + L" ← " + name, err);
    if (a.formShift == oldName) a.formShift = name;
    LoadSettings();
    SetStatus(L"تم تعديل اسم الوردية، والأعمال المسجلة عليها اتحدّثت.");
    InvalidateRect(a.hwnd, nullptr, FALSE);
}

void ActShiftDelete() {
    App& a = A();
    if (a.setShiftTable.sel < 0 || a.setShiftTable.sel >= (int)a.shifts.size()) {
        ErrorBox(L"اختر صفًا من قائمة الورديات أولًا.");
        return;
    }
    wstring name = a.shifts[a.setShiftTable.sel];
    if (!AskBox(L"حذف الوردية «" + name + L"» من القائمة؟")) return;
    wstring err;
    if (!a.db.DeleteShift(name, err)) { ErrorBox(err); return; }
    a.db.AddAudit(L"حذف وردية", name, err);
    a.setShiftTable.sel = -1;
    LoadSettings();
    SetStatus(L"تم حذف الوردية.");
    InvalidateRect(a.hwnd, nullptr, FALSE);
}

void ActBackup() {
    App& a = A();
    wstring folder = JoinPath(ExeFolder(), L"backups");
    EnsureFolder(folder);
    wstring name = L"worklog-" + TimestampForFile() + L".db";
    wstring path = JoinPath(folder, name);
    wstring err;
    if (!biz::ExportBackup(a.db, path, err)) { ErrorBox(err); return; }
    a.db.AddAudit(L"نسخة احتياطية", name, err);
    InfoBox(L"تم إنشاء نسخة احتياطية:\n" + path + L"\n\nومعاها مجلد الصور.");
}

void ActRestore() {
    App& a = A();
    wstring path;
    if (!OpenFileDialog(a.hwnd, L"اختر ملف نسخة احتياطية",
                        L"Database Files\0*.db\0All Files\0*.*\0", path)) return;
    wstring err;
    if (!biz::ValidateBackupFile(path, err)) { ErrorBox(err); return; }
    if (!AskBox(L"استعادة النسخة دي؟ البيانات الحالية هتتستبدل، وهياخد نسخة أمان قبلها.")) return;
    wstring folder = JoinPath(ExeFolder(), L"backups");
    EnsureFolder(folder);
    wstring safety = JoinPath(folder, L"pre-restore-" + TimestampForFile() + L".db");
    if (!CopyFileW(a.dbPath.c_str(), safety.c_str(), TRUE)) {
        ErrorBox(L"تعذر أخذ نسخة الأمان — تم إلغاء الاستعادة، والبيانات الحالية زي ما هي.");
        return;
    }
    a.db.Close();
    if (!CopyFileW(path.c_str(), a.dbPath.c_str(), FALSE)) {
        ErrorBox(L"تعذر استبدال ملف قاعدة البيانات.");
        wstring notice;
        a.db.Open(a.dbPath, err, notice);
        return;
    }
    wstring notice;
    if (!a.db.Open(a.dbPath, err, notice)) { ErrorBox(err); return; }
    // the images saved beside the backup go back to data\photos as well
    wstring photoErr;
    biz::RestoreBackupPhotos(path, photoErr);
    a.eqId.clear();
    LoadAllLists();
    LoadHome();
    LoadSettings();
    SetStatus(L"تمت استعادة النسخة الاحتياطية.");
    InvalidateRect(a.hwnd, nullptr, FALSE);
    if (!photoErr.empty()) InfoBox(L"تمت الاستعادة. نسخة الأمان: " + safety + L"\n\nتحذير: " + photoErr);
    else InfoBox(L"تمت الاستعادة. نسخة الأمان: " + safety + L"\nوالصور رجعت مع القاعدة.");
}

// ---------------- command dispatch ----------------
void RunCommand(int id) {
    App& a = A();
    switch (id) {
    case ID_HOME_PREV:
        a.homeDate = AddDaysIso(a.homeDate, -1);
        SetFieldValue(ID_HOME_DATE, a.homeDate);
        LoadHome(); LayoutScreen(SC_HOME); InvalidateRect(a.hwnd, nullptr, FALSE);
        break;
    case ID_HOME_NEXT:
        a.homeDate = AddDaysIso(a.homeDate, 1);
        SetFieldValue(ID_HOME_DATE, a.homeDate);
        LoadHome(); LayoutScreen(SC_HOME); InvalidateRect(a.hwnd, nullptr, FALSE);
        break;
    case ID_HOME_TODAY:
        a.homeDate = TodayIso();
        SetFieldValue(ID_HOME_DATE, a.homeDate);
        LoadHome(); LayoutScreen(SC_HOME); InvalidateRect(a.hwnd, nullptr, FALSE);
        break;
    case ID_HOME_DATE: {
        wstring iso;
        if (!ShowDatePicker(a.hwnd, a.homeDate, iso)) break;
        a.homeDate = iso;
        LoadHome();
        RefreshChoice();
        break;
    }
    case ID_HOME_NEW: ActNewOrder(); break;
    case ID_HOME_NOWORK: ActMarkDayNoWork(); break;
    case ID_HOME_PRINT: ActHomePrint(); break;
    case ID_HOME_CSV: ActHomeCsv(); break;
    case ID_HOME_DELETE: ActDeleteSelectedHomeOrder(); break;
    case ID_HOME_PDF: ActSavePdf(); break;

    case ID_NEW_DATE: {
        wstring iso;
        if (!ShowDatePicker(a.hwnd, a.formDate, iso)) break;
        a.formDate = iso;
        RefreshChoice();
        break;
    }
    case ID_LOG_FROM:
    case ID_LOG_TO: {
        wstring cur = (id == ID_LOG_FROM) ? a.logFrom : a.logTo;
        wstring iso;
        if (!ShowDatePicker(a.hwnd, cur, iso)) break;
        if (id == ID_LOG_FROM) a.logFrom = iso; else a.logTo = iso;
        LoadLog();
        RefreshChoice();
        break;
    }
    case ID_REP_DATE: {
        wstring iso;
        if (!ShowDatePicker(a.hwnd, a.repDate, iso)) break;
        a.repDate = iso;
        LoadReport();
        RefreshChoice();
        break;
    }
    case ID_NEW_SHIFT:
        ShowDropdown(Rect(0, 0, 0, 0), DropdownItems(ID_NEW_SHIFT), -1,
                     [](int idx) { ApplyChoice(ID_NEW_SHIFT, idx); });
        break;
    case ID_NEW_STATUS:
        ShowDropdown(Rect(0, 0, 0, 0), DropdownItems(ID_NEW_STATUS), -1,
                     [](int idx) { ApplyChoice(ID_NEW_STATUS, idx); });
        break;
    case ID_NEW_TYPE:
        ShowDropdown(Rect(0, 0, 0, 0), DropdownItems(ID_NEW_TYPE), -1,
                     [](int idx) { ApplyChoice(ID_NEW_TYPE, idx); });
        break;
    case ID_NEW_EQUIP: {
        vector<wstring> items = DropdownItems(ID_NEW_EQUIP);
        ShowDropdown(Rect(0, 0, 0, 0), items, -1,
                     [](int idx) { ApplyChoice(ID_NEW_EQUIP, idx); });
        break;
    }
    case ID_NEW_EXEC: {
        vector<wstring> items;
        for (size_t i = 0; i < a.executors.size(); i++) {
            bool sel = false;
            for (size_t k = 0; k < a.formExecutors.size(); k++) {
                if (a.formExecutors[k] == a.executors[i].id) sel = true;
            }
            items.push_back((sel ? L"✓ " : L"   ") + a.executors[i].name);
        }
        if (items.empty()) { ErrorBox(L"أضف أسماء المنفذين من شاشة الإعدادات الأول."); break; }
        ShowDropdown(Rect(0, 0, 0, 0), items, -1, [](int idx) {
            App& app = A();
            if (idx < 0 || idx >= (int)app.executors.size()) return;
            wstring id = app.executors[idx].id;
            bool found = false;
            for (size_t k = 0; k < app.formExecutors.size(); k++) {
                if (app.formExecutors[k] == id) {
                    app.formExecutors.erase(app.formExecutors.begin() + k);
                    found = true;
                    break;
                }
            }
            if (!found) app.formExecutors.push_back(id);
            RefreshChoice();
        });
        break;
    }
    case ID_NEW_PHOTOS: {
        if ((int)a.formPhotos.size() >= kMaxPhotos) { ErrorBox(L"الحد الأقصى 6 صور للعمل الواحد."); break; }
        wstring path;
        if (!OpenFileDialog(a.hwnd, L"اختر صورة", L"Images\0*.jpg;*.jpeg;*.png;*.bmp\0All Files\0*.*\0", path)) break;
        wstring folder = JoinPath(JoinPath(ExeFolder(), L"data"), L"photos");
        EnsureFolder(folder);
        wstring ext = L".jpg";
        size_t dot = path.find_last_of(L'.');
        if (dot != wstring::npos) ext = path.substr(dot);
        wstring name = NewId() + ext;
        if (!CopyFileW(path.c_str(), JoinPath(folder, name).c_str(), FALSE)) { ErrorBox(L"تعذر نسخ الصورة."); break; }
        PhotoRec p;
        p.orderId = a.formId;
        p.fileName = name;
        if (a.formId.empty()) {
            a.formPhotos.push_back(p);
        } else {
            wstring err;
            if (!a.db.AddPhoto(p, err)) { ErrorBox(err); break; }
            a.formPhotos.push_back(p);
        }
        RefreshChoice();
        break;
    }
    case ID_NEW_SAVE: ActSaveOrder(); break;
    case ID_NEW_CLEAR: ActClearForm(); break;

    case ID_LOG_EQUIP:
        ShowDropdown(Rect(0, 0, 0, 0), DropdownItems(ID_LOG_EQUIP), -1,
                     [](int idx) { ApplyChoice(ID_LOG_EQUIP, idx); });
        break;
    case ID_LOG_TYPE:
        ShowDropdown(Rect(0, 0, 0, 0), DropdownItems(ID_LOG_TYPE), -1,
                     [](int idx) { ApplyChoice(ID_LOG_TYPE, idx); });
        break;
    case ID_LOG_STATUS:
        ShowDropdown(Rect(0, 0, 0, 0), DropdownItems(ID_LOG_STATUS), -1,
                     [](int idx) { ApplyChoice(ID_LOG_STATUS, idx); });
        break;
    case ID_LOG_EXEC:
        ShowDropdown(Rect(0, 0, 0, 0), DropdownItems(ID_LOG_EXEC), -1,
                     [](int idx) { ApplyChoice(ID_LOG_EXEC, idx); });
        break;
    case ID_LOG_TRASH:
        a.logTrash = !a.logTrash;
        LoadLog();
        LayoutScreen(SC_LOG);
        InvalidateRect(a.hwnd, nullptr, FALSE);
        break;
    case ID_LOG_EDIT: ActEditSelectedOrder(); break;
    case ID_LOG_DELETE: ActDeleteSelectedOrder(); break;
    case ID_LOG_PDF: ActSavePdf(); break;
    case ID_LOG_RESTORE: ActRestoreSelectedOrder(); break;
    case ID_LOG_CSV: ActLogCsv(); break;
    case ID_LOG_PRINT: ActLogPrint(); break;
    case ID_LOG_PREV:
        if (a.table.scroll > 0) { a.table.scroll -= a.logPageSize; a.table.Clamp(); }
        if (a.logPage > 0) a.logPage--;
        InvalidateRect(a.hwnd, nullptr, FALSE);
        break;
    case ID_LOG_NEXT:
        if (a.table.scroll + a.logPageSize < (int)a.logRows.size()) {
            a.table.scroll += a.logPageSize;
            a.logPage++;
            a.table.Clamp();
        }
        InvalidateRect(a.hwnd, nullptr, FALSE);
        break;

    case ID_EQ_PICK: {
        vector<wstring> items = DropdownItems(ID_EQ_PICK);
        if (items.empty()) { ErrorBox(L"قائمة المعدات فاضية — ضيف معدة من الإعدادات."); break; }
        ShowDropdown(Rect(0, 0, 0, 0), items, -1,
                     [](int idx) { ApplyChoice(ID_EQ_PICK, idx); });
        break;
    }
    case ID_EQ_NEXT:
    case ID_EQ_PREV: {
        if (a.equipment.empty()) break;
        int cur = 0;
        for (size_t i = 0; i < a.equipment.size(); i++) if (a.equipment[i].id == a.eqId) cur = (int)i;
        cur += (id == ID_EQ_NEXT) ? 1 : -1;
        if (cur < 0) cur = 0;
        if (cur >= (int)a.equipment.size()) cur = (int)a.equipment.size() - 1;
        a.eqId = a.equipment[cur].id;
        LoadEquipmentList();
        LayoutScreen(SC_EQUIPMENT);
        InvalidateRect(a.hwnd, nullptr, FALSE);
        break;
    }

    case ID_SET_EXEC_ADD: ActExecutorAdd(); break;
    case ID_SET_EXEC_EDIT: ActExecutorEdit(); break;
    case ID_SET_EXEC_DEL: ActExecutorDelete(); break;
    case ID_SET_EQ_ADD: ActEquipmentAdd(); break;
    case ID_SET_EQ_EDIT: ActEquipmentEdit(); break;
    case ID_SET_EQ_DEL: ActEquipmentDelete(); break;
    case ID_SET_SHIFT_ADD: ActShiftAdd(); break;
    case ID_SET_SHIFT_EDIT: ActShiftEdit(); break;
    case ID_SET_SHIFT_DEL: ActShiftDelete(); break;
    case ID_SET_BACKUP: ActBackup(); break;
    case ID_SET_RESTORE: ActRestore(); break;

    case ID_REP_PREV:
        a.repDate = AddDaysIso(a.repDate, -1);
        SetFieldValue(ID_REP_DATE, a.repDate);
        LoadReport(); LayoutScreen(SC_REPORTS); InvalidateRect(a.hwnd, nullptr, FALSE);
        break;
    case ID_REP_NEXT:
        a.repDate = AddDaysIso(a.repDate, 1);
        SetFieldValue(ID_REP_DATE, a.repDate);
        LoadReport(); LayoutScreen(SC_REPORTS); InvalidateRect(a.hwnd, nullptr, FALSE);
        break;
    case ID_REP_TODAY:
        a.repDate = TodayIso();
        SetFieldValue(ID_REP_DATE, a.repDate);
        LoadReport(); LayoutScreen(SC_REPORTS); InvalidateRect(a.hwnd, nullptr, FALSE);
        break;
    case ID_REP_PRINT: ActReportPrint(); break;
    case ID_REP_CSV: ActReportCsv(); break;
    case ID_REP_PDF: ActSavePdf(); break;
    default: break;
    }
}

}  // namespace ui
