#pragma once
#include "app.h"
#include "models.h"

struct sqlite3;

// Thin, transaction-aware wrapper around the bundled SQLite amalgamation.
class Db {
public:
    Db() {}
    ~Db() { Close(); }

    bool Open(const wstring& path, wstring& err, wstring& notice);
    const wstring& Path() const { return path_; }
    void Close();
    bool IsOpen() const { return db_ != nullptr; }
    sqlite3* raw() { return db_; }
    wstring LastError() const;
    bool Exec(const char* sql, wstring& err);
    bool TableExists(const char* name);
    bool Begin(wstring& err);
    bool Commit(wstring& err);
    void Rollback();

    // ---- equipment
    bool LoadEquipment(vector<Equipment>& out, wstring& err);
    bool GetEquipment(const wstring& id, Equipment& out, bool& found, wstring& err);
    bool EquipmentByName(const wstring& name, Equipment& out, bool& found, wstring& err);
    bool EquipmentCodeTaken(const wstring& code, const wstring& exceptId, wstring& err);
    bool InsertEquipment(Equipment& e, wstring& err);
    bool UpdateEquipment(const Equipment& e, wstring& err);
    bool DeleteEquipment(const wstring& id, wstring& err);

    // ---- executors
    bool LoadExecutors(vector<Executor>& out, wstring& err);
    bool InsertExecutor(Executor& e, wstring& err);
    bool RenameExecutor(const wstring& id, const wstring& name, wstring& err);
    bool DeleteExecutor(const wstring& id, wstring& err);
    bool ExecutorNameTaken(const wstring& name, const wstring& exceptId, wstring& err);

    // ---- shifts
    bool LoadShifts(vector<wstring>& out, wstring& err);
    bool InsertShift(const wstring& name, wstring& err);
    bool RenameShift(const wstring& oldName, const wstring& newName, wstring& err);
    bool DeleteShift(const wstring& name, wstring& err);

    // ---- work orders
    bool NextOrderNumber(wstring& out, wstring& err);
    bool InsertOrder(WorkOrder& o, wstring& err);
    bool UpdateOrder(const WorkOrder& o, wstring& err);
    bool GetOrder(const wstring& id, WorkOrder& out, bool& found, wstring& err);
    bool LoadOrders(const wstring& from, const wstring& to, const wstring& equipmentId,
                    const wstring& workType, const wstring& status, const wstring& executorId,
                    const wstring& search, bool deletedOnly, vector<WorkOrder>& out, wstring& err);
    bool SetOrderDeleted(const wstring& id, bool deleted, wstring& err);
    bool GetDayStats(const wstring& date, DayStats& out, wstring& err);
    bool OrderNumbersForDate(const wstring& date, vector<wstring>& out, wstring& err);
    bool SetOrderExecutors(const wstring& orderId, const vector<wstring>& ids, wstring& err);
    bool OrderExecutors(const wstring& orderId, vector<wstring>& ids, vector<wstring>& names, wstring& err);
    bool AddPhoto(PhotoRec& p, wstring& err);
    bool LoadPhotos(const wstring& orderId, vector<PhotoRec>& out, wstring& err);
    bool DeletePhoto(const wstring& id, wstring& err);

    // ---- day notes
    bool GetDayNote(const wstring& date, DayNote& out, wstring& err);
    bool SetDayNote(const DayNote& n, wstring& err);
    bool ClearDayNote(const wstring& date, wstring& err);
    bool LoadDayNotes(const wstring& from, const wstring& to, vector<DayNote>& out, wstring& err);

    // ---- hidden change history (stored, never shown)
    bool AddChange(const wstring& orderId, const wstring& field, const wstring& oldValue,
                   const wstring& newValue, wstring& err);
    bool LoadChanges(const wstring& orderId, vector<ChangeRec>& out, wstring& err);

    // ---- audit + settings
    bool AddAudit(const wstring& action, const wstring& detail, wstring& err);
    bool LoadAudit(int limit, vector<AuditEntry>& out, wstring& err);
    bool GetSetting(const wstring& key, wstring& value, bool& found, wstring& err);
    bool SetSetting(const wstring& key, const wstring& value, wstring& err);

    // ---- generic read helper used by reports and the backup exporter
    bool QueryRows(const std::string& sql, vector<vector<wstring> >& out, wstring& err);
    bool CountRows(const char* table, int& out, wstring& err);

private:
    sqlite3* db_ = nullptr;
    wstring path_;
    bool QuickCheck(wstring& msg);
    bool SettingExistsRaw(const wstring& key, bool& found);
    bool SettingValueRaw(const wstring& key, wstring& value, bool& found);
    bool EnsureColumn(const char* table, const char* column, const char* decl, wstring& err);
    bool EnsureSchemaExtras(wstring& err);
    bool SeedDefaults(wstring& err);
};
