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

// ---------------- click handling ----------------
void OnClick(int x, int y, bool right) {
    App& a = A();
    (void)right;
    int tab = TabAt(x, y);
    if (tab >= 0) { Navigate(tab); return; }
    for (size_t i = 0; i < a.buttons.size(); i++) {
        if (a.buttons[i].enabled && a.buttons[i].r.Has(x, y)) {
            RunCommand(a.buttons[i].id);
            return;
        }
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
        }
        return;
    }
    if (a.screen == SC_SETTINGS) {
        InvalidateRect(a.hwnd, nullptr, FALSE);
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
    int hover = a.table.RowAt(x, y);
    if (hot != a.hotButton || hover != a.table.hover) {
        a.hotButton = hot;
        a.table.hover = hover;
        InvalidateRect(a.hwnd, nullptr, FALSE);
    }
}

void OnWheel(int delta) {
    App& a = A();
    int before = a.table.scroll;
    if (delta < 0) a.table.scroll += 3; else a.table.scroll -= 3;
    a.table.Clamp();
    if (a.table.scroll != before) InvalidateRect(a.hwnd, nullptr, FALSE);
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

void ActNewOrder() {
    App& a = A();
    ResetForm();
    Navigate(SC_NEW);
    SetFieldValue(ID_NEW_DATE, a.formDate);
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
    Navigate(SC_NEW);
    SetFieldValue(ID_NEW_DATE, a.formDate);
    SetFieldValue(ID_NEW_HOURS, a.formHours);
    SetFieldValue(ID_NEW_DESC, a.formDesc);
    SetFieldValue(ID_NEW_STOP, a.formStop);
    InvalidateRect(a.hwnd, nullptr, FALSE);
}

void ActClearForm() {
    App& a = A();
    ResetForm();
    Navigate(SC_NEW);
    SetFieldValue(ID_NEW_DATE, a.formDate);
    SetFieldValue(ID_NEW_HOURS, a.formHours);
    SetFieldValue(ID_NEW_DESC, L"");
    SetFieldValue(ID_NEW_STOP, L"");
    InvalidateRect(a.hwnd, nullptr, FALSE);
}

void ActSaveOrder() {
    App& a = A();
    biz::OrderInput in;
    in.id = a.formId;
    in.date = FieldValue(ID_NEW_DATE);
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
    SetStatus(msg);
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

static wstring ReportHtmlPath(const wstring& name) {
    wstring folder = JoinPath(ExeFolder(), L"data");
    EnsureFolder(folder);
    return JoinPath(folder, name);
}

void ActHomePrint() {
    App& a = A();
    biz::ReportData data;
    wstring err;
    if (!biz::BuildDailyReport(a.db, a.homeDate, data, err)) { ErrorBox(err); return; }
    wstring path = ReportHtmlPath(L"report-daily.html");
    std::string html = WToUtf8(biz::BuildReportHtml(data));
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) { ErrorBox(L"تعذر إنشاء ملف التقرير."); return; }
    DWORD written = 0;
    WriteFile(h, html.data(), (DWORD)html.size(), &written, nullptr);
    CloseHandle(h);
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
    InfoBox(L"تم تصدير الملف:\n" + path);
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
    InfoBox(L"تم تصدير الملف:\n" + path);
}

void ActLogPrint() {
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
    wstring path = ReportHtmlPath(L"report-log.html");
    std::string html = WToUtf8(biz::BuildReportHtml(data));
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) { ErrorBox(L"تعذر إنشاء ملف التقرير."); return; }
    DWORD written = 0;
    WriteFile(h, html.data(), (DWORD)html.size(), &written, nullptr);
    CloseHandle(h);
    wstring err;
    if (!biz::OpenInBrowser(path, err)) ErrorBox(err);
}

void ActReportPrint() {
    App& a = A();
    biz::ReportData data;
    wstring err;
    if (!biz::BuildDailyReport(a.db, a.repDate, data, err)) { ErrorBox(err); return; }
    wstring path = ReportHtmlPath(L"report-daily.html");
    std::string html = WToUtf8(biz::BuildReportHtml(data));
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) { ErrorBox(L"تعذر إنشاء ملف التقرير."); return; }
    DWORD written = 0;
    WriteFile(h, html.data(), (DWORD)html.size(), &written, nullptr);
    CloseHandle(h);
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
    InfoBox(L"تم تصدير الملف:\n" + path);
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

void ActEquipmentEdit() {
    App& a = A();
    if (a.eqId.empty()) { ErrorBox(L"اختر معدة أولًا."); return; }
    Equipment cur;
    bool found = false;
    wstring err;
    if (!a.db.GetEquipment(a.eqId, cur, found, err) || !found) { ErrorBox(L"المعدة غير موجودة."); return; }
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
    if (a.eqId.empty()) { ErrorBox(L"اختر معدة أولًا."); return; }
    Equipment cur;
    bool found = false;
    wstring err;
    if (!a.db.GetEquipment(a.eqId, cur, found, err) || !found) { ErrorBox(L"المعدة غير موجودة."); return; }
    if (!AskBox(L"حذف المعدة «" + cur.name + L"» من القائمة؟ الأعمال المسجلة عليها بتفضل زي ما هي.")) return;
    if (!a.db.DeleteEquipment(a.eqId, err)) { ErrorBox(err); return; }
    a.db.AddAudit(L"حذف معدة", cur.name, err);
    a.eqId.clear();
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

void ActExecutorDelete() {
    App& a = A();
    if (a.executors.empty()) return;
    wstring name;
    if (!ShowInputBox(a.hwnd, L"اسم المنفذ المراد حذفه", name)) return;
    name = Trim(name);
    for (size_t i = 0; i < a.executors.size(); i++) {
        if (a.executors[i].name == name) {
            wstring err;
            if (!a.db.DeleteExecutor(a.executors[i].id, err)) { ErrorBox(err); return; }
            a.db.AddAudit(L"حذف منفذ", name, err);
            LoadSettings();
            InvalidateRect(a.hwnd, nullptr, FALSE);
            return;
        }
    }
    ErrorBox(L"الاسم غير موجود في القائمة.");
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

void ActShiftDelete() {
    App& a = A();
    wstring name;
    if (!ShowInputBox(a.hwnd, L"اسم الوردية المراد حذفها", name)) return;
    name = Trim(name);
    wstring err;
    if (!a.db.DeleteShift(name, err)) { ErrorBox(err); return; }
    a.db.AddAudit(L"حذف وردية", name, err);
    LoadSettings();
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
        wstring v = a.homeDate;
        if (!ShowInputBox(a.hwnd, L"تاريخ اليوم — اكتبه بصيغة 2026-12-22", v)) break;
        v = Trim(v);
        if (!IsIsoDate(v)) { ErrorBox(L"صيغة التاريخ لازم تكون سنة-شهر-يوم، مثال 2026-12-22."); break; }
        a.homeDate = v;
        LoadHome();
        LayoutScreen(SC_HOME);
        InvalidateRect(a.hwnd, nullptr, FALSE);
        break;
    }
    case ID_HOME_NEW: ActNewOrder(); break;
    case ID_HOME_NOWORK: ActMarkDayNoWork(); break;
    case ID_HOME_PRINT: ActHomePrint(); break;
    case ID_HOME_CSV: ActHomeCsv(); break;

    case ID_NEW_DATE: {
        wstring v = a.formDate;
        if (!ShowInputBox(a.hwnd, L"تاريخ العمل — اكتبه بصيغة 2026-12-22", v)) break;
        v = Trim(v);
        if (!IsIsoDate(v)) { ErrorBox(L"صيغة التاريخ لازم تكون سنة-شهر-يوم، مثال 2026-12-22."); break; }
        a.formDate = v;
        LayoutScreen(SC_NEW);
        InvalidateRect(a.hwnd, nullptr, FALSE);
        break;
    }
    case ID_LOG_FROM:
    case ID_LOG_TO: {
        wstring v = (id == ID_LOG_FROM) ? a.logFrom : a.logTo;
        if (!ShowInputBox(a.hwnd, L"تاريخ الفلتر — اكتبه بصيغة 2026-12-22", v)) break;
        v = Trim(v);
        if (!IsIsoDate(v)) { ErrorBox(L"صيغة التاريخ لازم تكون سنة-شهر-يوم، مثال 2026-12-22."); break; }
        if (id == ID_LOG_FROM) a.logFrom = v; else a.logTo = v;
        LoadLog();
        LayoutScreen(SC_LOG);
        InvalidateRect(a.hwnd, nullptr, FALSE);
        break;
    }
    case ID_REP_DATE: {
        wstring v = a.repDate;
        if (!ShowInputBox(a.hwnd, L"تاريخ التقرير — اكتبه بصيغة 2026-12-22", v)) break;
        v = Trim(v);
        if (!IsIsoDate(v)) { ErrorBox(L"صيغة التاريخ لازم تكون سنة-شهر-يوم، مثال 2026-12-22."); break; }
        a.repDate = v;
        LoadReport();
        LayoutScreen(SC_REPORTS);
        InvalidateRect(a.hwnd, nullptr, FALSE);
        break;
    }
    case ID_NEW_SHIFT: {
        vector<wstring> items = a.shifts;
        if (items.empty()) items.push_back(L"صباحية A");
        ShowDropdown(Rect(0, 0, 0, 0), items, -1, [](int idx) {
            App& app = A();
            vector<wstring> its = app.shifts;
            if (its.empty()) its.push_back(L"صباحية A");
            if (idx >= 0 && idx < (int)its.size()) app.formShift = its[idx];
            InvalidateRect(app.hwnd, nullptr, FALSE);
        });
        break;
    }
    case ID_NEW_STATUS: {
        vector<wstring> items = AllStatuses();
        ShowDropdown(Rect(0, 0, 0, 0), items, -1, [](int idx) {
            App& app = A();
            vector<wstring> its = AllStatuses();
            if (idx >= 0 && idx < (int)its.size()) {
                app.formStatus = its[idx];
                if (app.formStatus != kStatusStopped) app.formStop.clear();
            }
            LayoutScreen(SC_NEW);
            InvalidateRect(app.hwnd, nullptr, FALSE);
        });
        break;
    }
    case ID_NEW_TYPE: {
        vector<wstring> items = AllWorkTypes();
        ShowDropdown(Rect(0, 0, 0, 0), items, -1, [](int idx) {
            App& app = A();
            vector<wstring> its = AllWorkTypes();
            if (idx >= 0 && idx < (int)its.size()) app.formType = its[idx];
            InvalidateRect(app.hwnd, nullptr, FALSE);
        });
        break;
    }
    case ID_NEW_EQUIP: {
        vector<wstring> items;
        vector<wstring> keys;
        for (size_t i = 0; i < a.equipment.size(); i++) {
            items.push_back(a.equipment[i].name);
            keys.push_back(a.equipment[i].id);
        }
        items.push_back(L"➕ معدة أخرى (اكتب اسمها)…");
        keys.push_back(L"@new");
        ShowDropdownKeys(Rect(0, 0, 0, 0), items, keys, a.formEquipmentId, [](int idx) {
            App& app = A();
            vector<wstring> its, ks;
            for (size_t i = 0; i < app.equipment.size(); i++) {
                its.push_back(app.equipment[i].name);
                ks.push_back(app.equipment[i].id);
            }
            its.push_back(L"➕ معدة أخرى (اكتب اسمها)…");
            ks.push_back(L"@new");
            if (idx < 0 || idx >= (int)ks.size()) return;
            if (ks[idx] == L"@new") {
                wstring name;
                if (!ShowInputBox(app.hwnd, L"اسم المعدة الجديدة", name)) return;
                name = Trim(name);
                if (name.empty()) return;
                if (!AskBox(L"المعدة «" + name + L"» مش في القائمة. أضيفها وأحفظها؟")) return;
                wstring err, id;
                bool created = false;
                if (!biz::EnsureEquipment(app.db, name, id, created, err)) { ErrorBox(err); return; }
                app.formEquipmentId = id;
                LoadAllLists();
                app.db.AddAudit(L"إضافة معدة", name, err);
            } else {
                app.formEquipmentId = ks[idx];
            }
            LayoutScreen(SC_NEW);
            InvalidateRect(app.hwnd, nullptr, FALSE);
        });
        break;
    }
    case ID_NEW_EXEC: {
        vector<wstring> items;
        vector<wstring> keys;
        for (size_t i = 0; i < a.executors.size(); i++) {
            bool sel = false;
            for (size_t k = 0; k < a.formExecutors.size(); k++) if (a.formExecutors[k] == a.executors[i].id) sel = true;
            items.push_back((sel ? L"✓ " : L"   ") + a.executors[i].name);
            keys.push_back(a.executors[i].id);
        }
        if (items.empty()) { ErrorBox(L"أضف أسماء المنفذين من شاشة الإعدادات الأول."); break; }
        bool reopen = false;
        ShowDropdownKeys(Rect(0, 0, 0, 0), items, keys, L"", [&reopen](int idx) {
            App& app = A();
            if (idx < 0 || idx >= (int)app.executors.size()) return;
            wstring id = app.executors[idx].id;
            bool found = false;
            for (size_t k = 0; k < app.formExecutors.size(); k++) {
                if (app.formExecutors[k] == id) { app.formExecutors.erase(app.formExecutors.begin() + k); found = true; break; }
            }
            if (!found) app.formExecutors.push_back(id);
            reopen = true;
            LayoutScreen(SC_NEW);
            InvalidateRect(app.hwnd, nullptr, FALSE);
        });
        if (reopen) RunCommand(ID_NEW_EXEC);   // pick another name straight away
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
            // the order does not exist yet: keep it in memory until the order is saved
            a.formPhotos.push_back(p);
        } else {
            wstring err;
            if (!a.db.AddPhoto(p, err)) { ErrorBox(err); break; }
            a.formPhotos.push_back(p);
        }
        LayoutScreen(SC_NEW);
        InvalidateRect(a.hwnd, nullptr, FALSE);
        break;
    }
    case ID_NEW_SAVE: ActSaveOrder(); break;
    case ID_NEW_CLEAR: ActClearForm(); break;

    case ID_LOG_EQUIP: {
        vector<wstring> items;
        vector<wstring> keys;
        items.push_back(L"كل المعدات");
        keys.push_back(L"");
        for (size_t i = 0; i < a.equipment.size(); i++) {
            items.push_back(a.equipment[i].name);
            keys.push_back(a.equipment[i].id);
        }
        ShowDropdownKeys(Rect(0, 0, 0, 0), items, keys, a.logEquipId, [](int idx) {
            App& app = A();
            if (idx == 0) app.logEquipId.clear();
            else if (idx > 0 && idx <= (int)app.equipment.size()) app.logEquipId = app.equipment[idx - 1].id;
            LoadLog();
            LayoutScreen(SC_LOG);
            InvalidateRect(app.hwnd, nullptr, FALSE);
        });
        break;
    }
    case ID_LOG_TYPE: {
        vector<wstring> items;
        items.push_back(L"كل الأنواع");
        vector<wstring> types = AllWorkTypes();
        for (size_t i = 0; i < types.size(); i++) items.push_back(types[i]);
        ShowDropdown(Rect(0, 0, 0, 0), items, -1, [](int idx) {
            App& app = A();
            vector<wstring> its;
            its.push_back(L"");
            vector<wstring> t = AllWorkTypes();
            for (size_t i = 0; i < t.size(); i++) its.push_back(t[i]);
            if (idx >= 0 && idx < (int)its.size()) app.logType = its[idx];
            LoadLog();
            LayoutScreen(SC_LOG);
            InvalidateRect(app.hwnd, nullptr, FALSE);
        });
        break;
    }
    case ID_LOG_STATUS: {
        vector<wstring> items;
        items.push_back(L"كل الحالات");
        vector<wstring> st = AllStatuses();
        for (size_t i = 0; i < st.size(); i++) items.push_back(st[i]);
        ShowDropdown(Rect(0, 0, 0, 0), items, -1, [](int idx) {
            App& app = A();
            vector<wstring> its;
            its.push_back(L"");
            vector<wstring> s = AllStatuses();
            for (size_t i = 0; i < s.size(); i++) its.push_back(s[i]);
            if (idx >= 0 && idx < (int)its.size()) app.logStatus = its[idx];
            LoadLog();
            LayoutScreen(SC_LOG);
            InvalidateRect(app.hwnd, nullptr, FALSE);
        });
        break;
    }
    case ID_LOG_EXEC: {
        vector<wstring> items;
        vector<wstring> keys;
        items.push_back(L"كل المنفذين");
        keys.push_back(L"");
        for (size_t i = 0; i < a.executors.size(); i++) {
            items.push_back(a.executors[i].name);
            keys.push_back(a.executors[i].id);
        }
        ShowDropdownKeys(Rect(0, 0, 0, 0), items, keys, a.logExecId, [](int idx) {
            App& app = A();
            if (idx == 0) app.logExecId.clear();
            else if (idx > 0 && idx <= (int)app.executors.size()) app.logExecId = app.executors[idx - 1].id;
            LoadLog();
            LayoutScreen(SC_LOG);
            InvalidateRect(app.hwnd, nullptr, FALSE);
        });
        break;
    }
    case ID_LOG_TRASH:
        a.logTrash = !a.logTrash;
        LoadLog();
        LayoutScreen(SC_LOG);
        InvalidateRect(a.hwnd, nullptr, FALSE);
        break;
    case ID_LOG_EDIT: ActEditSelectedOrder(); break;
    case ID_LOG_DELETE: ActDeleteSelectedOrder(); break;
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
        vector<wstring> items;
        vector<wstring> keys;
        for (size_t i = 0; i < a.equipment.size(); i++) {
            items.push_back(a.equipment[i].code + L" — " + a.equipment[i].name);
            keys.push_back(a.equipment[i].id);
        }
        if (items.empty()) { ErrorBox(L"قائمة المعدات فاضية — ضيف معدة من الإعدادات."); break; }
        ShowDropdownKeys(Rect(0, 0, 0, 0), items, keys, a.eqId, [](int idx) {
            App& app = A();
            if (idx < 0 || idx >= (int)app.equipment.size()) return;
            app.eqId = app.equipment[idx].id;
            LoadEquipmentList();
            LayoutScreen(SC_EQUIPMENT);
            InvalidateRect(app.hwnd, nullptr, FALSE);
        });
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
    case ID_SET_EXEC_DEL: ActExecutorDelete(); break;
    case ID_SET_EQ_ADD: ActEquipmentAdd(); break;
    case ID_SET_EQ_EDIT: ActEquipmentEdit(); break;
    case ID_SET_EQ_DEL: ActEquipmentDelete(); break;
    case ID_SET_SHIFT_ADD: ActShiftAdd(); break;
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
    default: break;
    }
}

}  // namespace ui
