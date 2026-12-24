#pragma once
#include "app.h"
#include "models.h"
#include "db.h"

namespace biz {

// What the «تسجيل عمل» screen holds. An empty id means a new order.
struct OrderInput {
    wstring id;
    wstring number;
    wstring date, shift, status, equipmentId, workType, description, stopReason;
    double hours = 0;
    vector<wstring> executorIds;
};

bool SaveOrder(Db& db, OrderInput& in, wstring& err, wstring& msg);
bool DeleteOrder(Db& db, const wstring& id, wstring& err, wstring& msg);
bool RestoreOrder(Db& db, const wstring& id, wstring& err, wstring& msg);
bool MarkDayNoWork(Db& db, const wstring& date, const wstring& kind, wstring& err, wstring& msg);
bool ClearDayNoWork(Db& db, const wstring& date, wstring& err, wstring& msg);

// Adds the equipment to the list when the user typed a name that is not there yet.
bool EnsureEquipment(Db& db, const wstring& name, wstring& idOut, bool& created, wstring& err);

// ---- reports
struct ReportData {
    wstring title;
    wstring subtitle;
    vector<wstring> headers;
    vector<ReportRow> rows;
    wstring footer;
};

bool BuildDailyReport(Db& db, const wstring& date, ReportData& out, wstring& err);
bool ExportCsv(const wstring& path, const ReportData& data, wstring& err);
wstring BuildReportHtml(const ReportData& data);

// ---- the printed report: a summary on top, then one block per work with the
// whole description and stop reason, so nothing is ever cut on paper
struct ReportStat { wstring label, value; };

struct ReportWork {
    wstring number, date, equipment, type, status, shift, executors, hours;
    wstring description, stopReason;
};

struct ReportDoc {
    wstring title, subtitle, note, footer;
    vector<ReportStat> stats;
    vector<ReportWork> works;
};

bool BuildDayWorkReport(Db& db, const wstring& date, ReportDoc& out, wstring& err);
wstring BuildWorkReportHtml(const ReportDoc& doc);
bool OpenInBrowser(const wstring& htmlPath, wstring& err);

// ---- backup
bool ExportBackup(Db& db, const wstring& path, wstring& err);
bool ValidateBackupFile(const wstring& path, wstring& err);
bool RestoreBackupPhotos(const wstring& backupPath, wstring& err);

// ---- helpers
wstring SqlQuote(const wstring& v);

}  // namespace biz
