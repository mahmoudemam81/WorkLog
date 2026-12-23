#include "db.h"
#include "sqlite3.h"

namespace {

class Stmt {
public:
    Stmt(sqlite3* db, const char* sql) : db_(db), st_(nullptr) {
        if (sqlite3_prepare_v2(db, sql, -1, &st_, nullptr) != SQLITE_OK) st_ = nullptr;
    }
    ~Stmt() { if (st_) sqlite3_finalize(st_); }
    bool ok() const { return st_ != nullptr; }
    void Text(int i, const wstring& v) {
        std::string u = WToUtf8(v);
        sqlite3_bind_text(st_, i, u.c_str(), (int)u.size(), SQLITE_TRANSIENT);
    }
    void NullableText(int i, const wstring& v) {
        if (v.empty()) sqlite3_bind_null(st_, i);
        else Text(i, v);
    }
    void Int(int i, int v) { sqlite3_bind_int(st_, i, v); }
    void Dbl(int i, double v) { sqlite3_bind_double(st_, i, v); }
    bool Row() { last_ = sqlite3_step(st_); return last_ == SQLITE_ROW; }
    bool Done() { last_ = sqlite3_step(st_); return last_ == SQLITE_DONE; }
    // true when the last step failed (busy, locked, I/O) instead of ending normally
    bool Failed() const { return last_ != 0 && last_ != SQLITE_ROW && last_ != SQLITE_DONE; }
    int LastCode() const { return last_; }
    wstring T(int c) {
        const unsigned char* p = sqlite3_column_text(st_, c);
        if (!p) return wstring();
        return Utf8ToW(std::string((const char*)p, (size_t)sqlite3_column_bytes(st_, c)));
    }
    int I(int c) { return sqlite3_column_int(st_, c); }
    double D(int c) { return sqlite3_column_double(st_, c); }
    bool IsNull(int c) { return sqlite3_column_type(st_, c) == SQLITE_NULL; }
    int Cols() { return sqlite3_column_count(st_); }
private:
    sqlite3* db_;
    sqlite3_stmt* st_;
    int last_ = 0;
};

wstring SqlErr(sqlite3* db, const char* prefix) {
    wstring e = Utf8ToW(prefix ? prefix : "");
    if (db) { e += L": "; e += Utf8ToW(sqlite3_errmsg(db)); }
    return e;
}

// What the user is told when the database file is held by something else (another
// program, an antivirus scan, a backup tool). Never "not found": nothing was lost.
wstring BusyMessage() {
    return L"قاعدة البيانات مشغولة دلوقتي — برنامج تاني أو نسخة احتياطية ماسكة الملف. "
           L"استنى لحظة وحاول تاني (البيانات ما اتحفظتش).";
}

// A read that failed is not an empty result: report it instead of letting the
// caller say the row does not exist.
bool ReadFailed(Stmt& s, sqlite3* db, wstring& err) {
    if (!s.Failed()) return false;
    int code = s.LastCode();
    if (code == SQLITE_BUSY || code == SQLITE_LOCKED) err = BusyMessage();
    else err = SqlErr(db, "تعذر قراءة البيانات");
    return true;
}

// Arabic literals are written as UTF-8 byte escapes so the schema is identical
// no matter which code page the compiler was started with.
const char* kSchema =
    "PRAGMA foreign_keys=ON;"
    "CREATE TABLE IF NOT EXISTS Settings (Key TEXT PRIMARY KEY, Value TEXT NOT NULL);"
    "CREATE TABLE IF NOT EXISTS Equipment ("
    "  Id TEXT PRIMARY KEY, Code TEXT NOT NULL, Name TEXT NOT NULL, EqType TEXT, Power TEXT, Voltage TEXT,"
    "  Location TEXT, CommissionDate TEXT, State TEXT NOT NULL DEFAULT 'تشغيل',"
    "  IsDeleted INTEGER NOT NULL DEFAULT 0, CreatedAt TEXT, UpdatedAt TEXT);"
    "CREATE INDEX IF NOT EXISTS IX_Equipment_Code ON Equipment(Code);"
    "CREATE TABLE IF NOT EXISTS Executors ("
    "  Id TEXT PRIMARY KEY, Name TEXT NOT NULL, IsDeleted INTEGER NOT NULL DEFAULT 0, CreatedAt TEXT);"
    "CREATE INDEX IF NOT EXISTS IX_Executors_Name ON Executors(Name);"
    "CREATE TABLE IF NOT EXISTS Shifts (Name TEXT PRIMARY KEY, SortOrder INTEGER NOT NULL DEFAULT 0);"
    "CREATE TABLE IF NOT EXISTS WorkOrders ("
    "  Id TEXT PRIMARY KEY, Number TEXT NOT NULL, WorkDate TEXT NOT NULL, Shift TEXT,"
    "  Status TEXT NOT NULL, EquipmentId TEXT NOT NULL REFERENCES Equipment(Id), WorkType TEXT NOT NULL,"
    "  Description TEXT, StopReason TEXT, Hours REAL NOT NULL DEFAULT 0,"
    "  IsDeleted INTEGER NOT NULL DEFAULT 0, DeletedAt TEXT, CreatedAt TEXT, UpdatedAt TEXT);"
    "CREATE UNIQUE INDEX IF NOT EXISTS UX_WorkOrders_Number ON WorkOrders(Number);"
    "CREATE INDEX IF NOT EXISTS IX_WorkOrders_Date ON WorkOrders(WorkDate);"
    "CREATE INDEX IF NOT EXISTS IX_WorkOrders_Equip ON WorkOrders(EquipmentId);"
    "CREATE TABLE IF NOT EXISTS WorkOrderExecutors ("
    "  WorkOrderId TEXT NOT NULL REFERENCES WorkOrders(Id), ExecutorId TEXT NOT NULL,"
    "  PRIMARY KEY (WorkOrderId, ExecutorId));"
    "CREATE INDEX IF NOT EXISTS IX_WOE_Executor ON WorkOrderExecutors(ExecutorId);"
    "CREATE TABLE IF NOT EXISTS WorkOrderPhotos ("
    "  Id TEXT PRIMARY KEY, WorkOrderId TEXT NOT NULL REFERENCES WorkOrders(Id),"
    "  FileName TEXT NOT NULL, AddedAt TEXT);"
    "CREATE INDEX IF NOT EXISTS IX_Photos_Order ON WorkOrderPhotos(WorkOrderId);"
    "CREATE TABLE IF NOT EXISTS DayNotes ("
    "  WorkDate TEXT PRIMARY KEY, Kind TEXT NOT NULL, Note TEXT, CreatedAt TEXT);"
    "CREATE TABLE IF NOT EXISTS ChangeLog ("
    "  Id INTEGER PRIMARY KEY AUTOINCREMENT, WorkOrderId TEXT, Field TEXT,"
    "  OldValue TEXT, NewValue TEXT, ChangedAt TEXT);"
    "CREATE INDEX IF NOT EXISTS IX_ChangeLog_Order ON ChangeLog(WorkOrderId);"
    "CREATE TABLE IF NOT EXISTS AuditLog ("
    "  Id INTEGER PRIMARY KEY AUTOINCREMENT, CreatedAt TEXT NOT NULL, Action TEXT NOT NULL, Detail TEXT);";

// Bumped only when an additive schema change is added to EnsureSchemaExtras.
static const wchar_t* kSchemaVersion = L"1";

}  // namespace

static bool FileExistsW(const wstring& p) {
    DWORD a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

static wstring StampForFile() {
    SYSTEMTIME st;
    GetLocalTime(&st);
    return Fmt(L"%04d%02d%02d-%02d%02d%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
}

static wstring ParentFolder(const wstring& p) {
    size_t pos = p.find_last_of(L"\\/");
    return pos == wstring::npos ? wstring() : p.substr(0, pos);
}

bool Db::QuickCheck(wstring& msg) {
    msg.clear();
    if (!db_) { msg = L"no connection"; return false; }
    sqlite3_stmt* st = nullptr;
    if (sqlite3_prepare_v2(db_, "PRAGMA quick_check;", -1, &st, nullptr) != SQLITE_OK) {
        msg = Utf8ToW(sqlite3_errmsg(db_));
        if (st) sqlite3_finalize(st);
        return false;
    }
    bool ok = false;
    if (sqlite3_step(st) == SQLITE_ROW) {
        const unsigned char* t = sqlite3_column_text(st, 0);
        ok = (t != nullptr) && (std::string((const char*)t) == "ok");
        if (!ok && t) msg = Utf8ToW((const char*)t);
    } else {
        msg = Utf8ToW(sqlite3_errmsg(db_));
    }
    sqlite3_finalize(st);
    return ok;
}

bool Db::SettingExistsRaw(const wstring& key, bool& found) {
    found = false;
    if (!db_) return false;
    sqlite3_stmt* st = nullptr;
    if (sqlite3_prepare_v2(db_, "SELECT 1 FROM Settings WHERE Key=?1", -1, &st, nullptr) != SQLITE_OK) {
        if (st) sqlite3_finalize(st);
        return false;   // older file without a Settings table: treated as "not done yet"
    }
    std::string k = WToUtf8(key);
    sqlite3_bind_text(st, 1, k.c_str(), (int)k.size(), SQLITE_TRANSIENT);
    found = (sqlite3_step(st) == SQLITE_ROW);
    sqlite3_finalize(st);
    return true;
}

bool Db::SettingValueRaw(const wstring& key, wstring& value, bool& found) {
    value.clear();
    found = false;
    if (!db_) return false;
    sqlite3_stmt* st = nullptr;
    if (sqlite3_prepare_v2(db_, "SELECT Value FROM Settings WHERE Key=?1", -1, &st, nullptr) != SQLITE_OK) {
        if (st) sqlite3_finalize(st);
        return false;   // older file without a Settings table: treated as "no version stored"
    }
    std::string k = WToUtf8(key);
    sqlite3_bind_text(st, 1, k.c_str(), (int)k.size(), SQLITE_TRANSIENT);
    if (sqlite3_step(st) == SQLITE_ROW) {
        const unsigned char* t = sqlite3_column_text(st, 0);
        if (t) value = Utf8ToW((const char*)t);
        found = true;
    }
    sqlite3_finalize(st);
    return true;
}

bool Db::EnsureColumn(const char* table, const char* column, const char* decl, wstring& err) {
    if (!TableExists(table)) return true;
    vector<vector<wstring> > rows;
    std::string sql = "PRAGMA table_info(";
    sql += table;
    sql += ")";
    if (!QueryRows(sql, rows, err)) return false;
    for (size_t i = 0; i < rows.size(); i++) {
        if (rows[i].size() > 1 && rows[i][1] == Utf8ToW(column)) return true;
    }
    std::string alter = "ALTER TABLE ";
    alter += table;
    alter += " ADD COLUMN ";
    alter += column;
    alter += " ";
    alter += decl;
    return Exec(alter.c_str(), err);
}

// Additive-only schema upgrades: missing tables come from kSchema, missing columns
// are added with ALTER TABLE. Nothing is ever dropped, renamed or rebuilt.
bool Db::EnsureSchemaExtras(wstring& err) {
    struct Col { const char* table; const char* column; const char* decl; };
    static const Col cols[] = {
        { "WorkOrders", "StopReason", "TEXT" },
        { "WorkOrders", "Hours", "REAL NOT NULL DEFAULT 0" },
        { "WorkOrders", "DeletedAt", "TEXT" },
        { "Equipment", "State", "TEXT NOT NULL DEFAULT 'تشغيل'" },
        { "Equipment", "CommissionDate", "TEXT" },
        { "DayNotes", "Note", "TEXT" },
        { "AuditLog", "Detail", "TEXT" }
    };
    const int count = (int)(sizeof(cols) / sizeof(cols[0]));
    for (int i = 0; i < count; i++) {
        if (!EnsureColumn(cols[i].table, cols[i].column, cols[i].decl, err)) return false;
    }
    return true;
}

// The station's equipment list is created once, with the twelve names the user
// asked for, and the three shifts. Nothing here ever overwrites what the user edited.
bool Db::SeedDefaults(wstring& err) {
    int eqCount = 0;
    if (!CountRows("Equipment", eqCount, err)) return false;
    if (eqCount == 0) {
        struct Seed { const wchar_t* name; const wchar_t* type; };
        static const Seed seeds[12] = {
            { L"المحول الرئيسى للوحدة 6", L"محول قدرة" },
            { L"المحول الرئيسى للوحدة 7", L"محول قدرة" },
            { L"المحول المساعد للوحدة 6", L"محول قدرة" },
            { L"المحول المساعد للوحدة 7", L"محول قدرة" },
            { L"محول الربط 1", L"محول ربط" },
            { L"محول الربط 2", L"محول ربط" },
            { L"محول الخدمات", L"محول خدمات" },
            { L"دائرة كفر الزيات 1", L"مغذي" },
            { L"دائرة كفر الزيات 2", L"مغذي" },
            { L"دائرة غرب دمياط", L"مغذي" },
            { L"GCB 6", L"قاطع GCB" },
            { L"GCB 7", L"قاطع GCB" }
        };
        for (int i = 0; i < 12; i++) {
            Equipment e;
            e.code = Fmt(L"EQ-%02d", i + 1);
            e.name = seeds[i].name;
            e.type = seeds[i].type;
            e.state = kEqRunning;
            if (!InsertEquipment(e, err)) return false;
        }
    }
    vector<wstring> shifts;
    if (!LoadShifts(shifts, err)) return false;
    if (shifts.empty()) {
        vector<wstring> def = DefaultShiftNames();
        for (size_t i = 0; i < def.size(); i++) {
            if (!InsertShift(def[i], err)) return false;
        }
    }
    return true;
}
bool Db::Open(const wstring& path, wstring& err, wstring& notice) {
    Close();
    path_ = path;
    notice.clear();
    bool existed = FileExistsW(path);

    int rc = sqlite3_open_v2(WToUtf8(path).c_str(), &db_,
                             SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr);
    if (rc != SQLITE_OK) {
        err = SqlErr(db_, "تعذر فتح قاعدة البيانات");
        Close();
        return false;
    }
    sqlite3_busy_timeout(db_, 4000);

    // An existing database is only ever opened. If it cannot be read it is moved
    // aside (never deleted) and a fresh one is created.
    if (existed) {
        wstring checkMsg;
        if (!QuickCheck(checkMsg)) {
            Close();
            wstring aside = path + L".corrupt-" + StampForFile();
            if (!MoveFileW(path.c_str(), aside.c_str())) {
                err = L"قاعدة البيانات غير قابلة للقراءة، وتعذر تحريكها جانبًا.";
                return false;
            }
            notice = L"ملف قاعدة البيانات كان تالفًا، فتم تحريكه جانبًا باسم:\n" + aside +
                     L"\nوتم إنشاء قاعدة بيانات جديدة فارغة.";
            rc = sqlite3_open_v2(WToUtf8(path).c_str(), &db_,
                                 SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr);
            if (rc != SQLITE_OK) {
                err = SqlErr(db_, "تعذر إنشاء قاعدة بيانات جديدة");
                Close();
                return false;
            }
            sqlite3_busy_timeout(db_, 4000);
            existed = false;
        }
    }

    wstring pragmaErr;
    Exec("PRAGMA journal_mode=DELETE;", pragmaErr);
    Exec("PRAGMA synchronous=FULL;", pragmaErr);
    Exec("PRAGMA foreign_keys=ON;", pragmaErr);

    // Safety copy of an existing database, taken before any schema work: on the
    // first open of an existing file, and again whenever the file was written by
    // an older schema version, so an upgrade can never run without a copy.
    if (existed) {
        bool done = false;
        SettingExistsRaw(L"FirstRunBackupDone", done);
        wstring fileVersion;
        bool hasVersion = false;
        SettingValueRaw(L"SchemaVersion", fileVersion, hasVersion);
        bool versionUpgrade = !hasVersion || fileVersion != kSchemaVersion;
        if (!done || versionUpgrade) {
            wstring bdir = JoinPath(ParentFolder(path), L"backups");
            if (EnsureFolder(bdir)) {
                wstring target = JoinPath(bdir, L"attendance-" + StampForFile() + L".db");
                if (CopyFileW(path.c_str(), target.c_str(), TRUE)) {
                    if (notice.empty()) notice = L"تم أخذ نسخة احتياطية تلقائية قبل أي تعديل:\n" + target;
                    else notice += L"\n\nونسخة احتياطية: " + target;
                }
            }
        }
    }

    if (!Exec(kSchema, err)) return false;
    if (!EnsureSchemaExtras(err)) return false;
    if (!SeedDefaults(err)) return false;

    wstring v;
    bool found = false;
    if (!GetSetting(L"SchemaVersion", v, found, err)) return false;
    if (!found) {
        if (!SetSetting(L"SchemaVersion", kSchemaVersion, err)) return false;
    }
    if (existed) SetSetting(L"FirstRunBackupDone", NowStamp(), err);
    return true;
}

void Db::Close() {
    if (db_) { sqlite3_close(db_); db_ = nullptr; }
}

wstring Db::LastError() const {
    if (!db_) return wstring();
    int code = sqlite3_errcode(db_);
    if (code == SQLITE_BUSY || code == SQLITE_LOCKED) return BusyMessage();
    return Utf8ToW(sqlite3_errmsg(db_));
}

bool Db::Exec(const char* sql, wstring& err) {
    char* msg = nullptr;
    if (sqlite3_exec(db_, sql, nullptr, nullptr, &msg) != SQLITE_OK) {
        err = msg ? Utf8ToW(msg) : LastError();
        if (msg) sqlite3_free(msg);
        return false;
    }
    if (msg) sqlite3_free(msg);
    return true;
}

bool Db::TableExists(const char* name) {
    Stmt s(db_, "SELECT 1 FROM sqlite_master WHERE name=?1");
    if (!s.ok()) return false;
    s.Text(1, Utf8ToW(name));
    return s.Row();
}

bool Db::Begin(wstring& err) { return Exec("BEGIN IMMEDIATE;", err); }
bool Db::Commit(wstring& err) { return Exec("COMMIT;", err); }
void Db::Rollback() { wstring e; Exec("ROLLBACK;", e); }

// ---------------- equipment ----------------
bool Db::LoadEquipment(vector<Equipment>& out, wstring& err) {
    out.clear();
    std::string sql =
        "SELECT e.Id, e.Code, e.Name, COALESCE(e.EqType,''), COALESCE(e.Power,''), COALESCE(e.Voltage,''),"
        " COALESCE(e.Location,''), COALESCE(e.CommissionDate,''), e.State,"
        " (SELECT COUNT(*) FROM WorkOrders w WHERE w.EquipmentId=e.Id AND w.IsDeleted=0),"
        " (SELECT COALESCE(MAX(w.WorkDate),'') FROM WorkOrders w WHERE w.EquipmentId=e.Id AND w.IsDeleted=0),"
        " (SELECT COALESCE(MAX(w.WorkDate),'') FROM WorkOrders w WHERE w.EquipmentId=e.Id AND w.IsDeleted=0"
        "   AND w.WorkType='" + WToUtf8(kTypeTest) + "')"
        " FROM Equipment e WHERE e.IsDeleted=0 ORDER BY e.Code";
    Stmt s(db_, sql.c_str());
    if (!s.ok()) { err = LastError(); return false; }
    while (s.Row()) {
        Equipment e;
        e.id = s.T(0); e.code = s.T(1); e.name = s.T(2); e.type = s.T(3);
        e.power = s.T(4); e.voltage = s.T(5); e.location = s.T(6);
        e.commissionDate = s.T(7); e.state = s.T(8);
        e.orderCount = s.I(9); e.lastOrderDate = s.T(10); e.lastTestDate = s.T(11);
        out.push_back(e);
    }
    return true;
}

bool Db::GetEquipment(const wstring& id, Equipment& out, bool& found, wstring& err) {
    found = false;
    Stmt s(db_, "SELECT Id, Code, Name, COALESCE(EqType,''), COALESCE(Power,''), COALESCE(Voltage,''),"
                " COALESCE(Location,''), COALESCE(CommissionDate,''), State FROM Equipment"
                " WHERE Id=?1 AND IsDeleted=0");
    if (!s.ok()) { err = LastError(); return false; }
    s.Text(1, id);
    if (!s.Row()) {
        if (ReadFailed(s, db_, err)) return false;
        return true;
    }
    out.id = s.T(0); out.code = s.T(1); out.name = s.T(2); out.type = s.T(3);
    out.power = s.T(4); out.voltage = s.T(5); out.location = s.T(6);
    out.commissionDate = s.T(7); out.state = s.T(8);
    found = true;
    return true;
}

bool Db::EquipmentByName(const wstring& name, Equipment& out, bool& found, wstring& err) {
    found = false;
    Stmt s(db_, "SELECT Id, Code, Name FROM Equipment WHERE Name=?1 AND IsDeleted=0 LIMIT 1");
    if (!s.ok()) { err = LastError(); return false; }
    s.Text(1, name);
    if (!s.Row()) return true;
    out.id = s.T(0); out.code = s.T(1); out.name = s.T(2);
    found = true;
    return true;
}

bool Db::EquipmentCodeTaken(const wstring& code, const wstring& exceptId, wstring& err) {
    Stmt s(db_, "SELECT 1 FROM Equipment WHERE Code=?1 AND Id<>?2 AND IsDeleted=0 LIMIT 1");
    if (!s.ok()) { err = LastError(); return true; }
    s.Text(1, code); s.Text(2, exceptId);
    return s.Row();
}

bool Db::InsertEquipment(Equipment& e, wstring& err) {
    if (e.id.empty()) e.id = NewId();
    if (e.state.empty()) e.state = kEqRunning;
    Stmt s(db_, "INSERT INTO Equipment (Id,Code,Name,EqType,Power,Voltage,Location,CommissionDate,State,"
                "IsDeleted,CreatedAt,UpdatedAt) VALUES (?1,?2,?3,?4,?5,?6,?7,?8,?9,0,?10,?10)");
    if (!s.ok()) { err = LastError(); return false; }
    s.Text(1, e.id); s.Text(2, e.code); s.Text(3, e.name);
    s.NullableText(4, e.type); s.NullableText(5, e.power); s.NullableText(6, e.voltage);
    s.NullableText(7, e.location); s.NullableText(8, e.commissionDate); s.Text(9, e.state);
    s.Text(10, NowStamp());
    if (!s.Done()) { err = LastError(); return false; }
    return true;
}

bool Db::UpdateEquipment(const Equipment& e, wstring& err) {
    Stmt s(db_, "UPDATE Equipment SET Code=?2, Name=?3, EqType=?4, Power=?5, Voltage=?6, Location=?7,"
                " CommissionDate=?8, State=?9, UpdatedAt=?10 WHERE Id=?1");
    if (!s.ok()) { err = LastError(); return false; }
    s.Text(1, e.id); s.Text(2, e.code); s.Text(3, e.name);
    s.NullableText(4, e.type); s.NullableText(5, e.power); s.NullableText(6, e.voltage);
    s.NullableText(7, e.location); s.NullableText(8, e.commissionDate); s.Text(9, e.state);
    s.Text(10, NowStamp());
    if (!s.Done()) { err = LastError(); return false; }
    return true;
}

bool Db::DeleteEquipment(const wstring& id, wstring& err) {
    Stmt s(db_, "UPDATE Equipment SET IsDeleted=1, UpdatedAt=?2 WHERE Id=?1");
    if (!s.ok()) { err = LastError(); return false; }
    s.Text(1, id); s.Text(2, NowStamp());
    if (!s.Done()) { err = LastError(); return false; }
    return true;
}

// ---------------- executors ----------------
bool Db::LoadExecutors(vector<Executor>& out, wstring& err) {
    out.clear();
    Stmt s(db_, "SELECT Id, Name FROM Executors WHERE IsDeleted=0 ORDER BY Name");
    if (!s.ok()) { err = LastError(); return false; }
    while (s.Row()) {
        Executor e;
        e.id = s.T(0); e.name = s.T(1);
        out.push_back(e);
    }
    return true;
}

bool Db::InsertExecutor(Executor& e, wstring& err) {
    if (e.id.empty()) e.id = NewId();
    Stmt s(db_, "INSERT INTO Executors (Id,Name,IsDeleted,CreatedAt) VALUES (?1,?2,0,?3)");
    if (!s.ok()) { err = LastError(); return false; }
    s.Text(1, e.id); s.Text(2, e.name); s.Text(3, NowStamp());
    if (!s.Done()) { err = LastError(); return false; }
    return true;
}

bool Db::RenameExecutor(const wstring& id, const wstring& name, wstring& err) {
    // the same name twice would make the executor picker ambiguous
    if (ExecutorNameTaken(name, id, err)) { err = L"فيه منفذ بنفس الاسم بالفعل."; return false; }
    Stmt s(db_, "UPDATE Executors SET Name=?2 WHERE Id=?1");
    if (!s.ok()) { err = LastError(); return false; }
    s.Text(1, id); s.Text(2, name);
    if (!s.Done()) { err = LastError(); return false; }
    return true;
}

bool Db::DeleteExecutor(const wstring& id, wstring& err) {
    Stmt s(db_, "UPDATE Executors SET IsDeleted=1 WHERE Id=?1");
    if (!s.ok()) { err = LastError(); return false; }
    s.Text(1, id);
    if (!s.Done()) { err = LastError(); return false; }
    return true;
}

bool Db::ExecutorNameTaken(const wstring& name, const wstring& exceptId, wstring& err) {
    Stmt s(db_, "SELECT 1 FROM Executors WHERE Name=?1 AND Id<>?2 AND IsDeleted=0 LIMIT 1");
    if (!s.ok()) { err = LastError(); return true; }
    s.Text(1, name); s.Text(2, exceptId);
    return s.Row();
}

// ---------------- shifts ----------------
bool Db::LoadShifts(vector<wstring>& out, wstring& err) {
    out.clear();
    Stmt s(db_, "SELECT Name FROM Shifts ORDER BY SortOrder, Name");
    if (!s.ok()) { err = LastError(); return false; }
    while (s.Row()) out.push_back(s.T(0));
    return true;
}

bool Db::InsertShift(const wstring& name, wstring& err) {
    Stmt s(db_, "INSERT OR IGNORE INTO Shifts (Name, SortOrder) VALUES (?1,"
                " (SELECT COALESCE(MAX(SortOrder),0)+1 FROM Shifts))");
    if (!s.ok()) { err = LastError(); return false; }
    s.Text(1, name);
    if (!s.Done()) { err = LastError(); return false; }
    return true;
}

// Renaming a shift moves the saved orders with it: WorkOrders.Shift holds the
// name, so both tables change together or not at all.
bool Db::RenameShift(const wstring& oldName, const wstring& newName, wstring& err) {
    if (oldName == newName) return true;
    Stmt chk(db_, "SELECT 1 FROM Shifts WHERE Name=?1 LIMIT 1");
    if (!chk.ok()) { err = LastError(); return false; }
    chk.Text(1, newName);
    if (chk.Row()) { err = L"فيه وردية بنفس الاسم بالفعل."; return false; }
    if (!Begin(err)) return false;
    {
        Stmt s(db_, "UPDATE Shifts SET Name=?1 WHERE Name=?2");
        if (!s.ok()) { Rollback(); err = LastError(); return false; }
        s.Text(1, newName);
        s.Text(2, oldName);
        if (!s.Done()) { Rollback(); err = LastError(); return false; }
    }
    {
        Stmt s(db_, "UPDATE WorkOrders SET Shift=?1 WHERE Shift=?2");
        if (!s.ok()) { Rollback(); err = LastError(); return false; }
        s.Text(1, newName);
        s.Text(2, oldName);
        if (!s.Done()) { Rollback(); err = LastError(); return false; }
    }
    return Commit(err);
}

bool Db::DeleteShift(const wstring& name, wstring& err) {
    Stmt s(db_, "DELETE FROM Shifts WHERE Name=?1");
    if (!s.ok()) { err = LastError(); return false; }
    s.Text(1, name);
    if (!s.Done()) { err = LastError(); return false; }
    return true;
}

// ---------------- work orders ----------------
bool Db::NextOrderNumber(wstring& out, wstring& err) {
    out.clear();
    int seq = 0;
    wstring v;
    bool found = false;
    if (!GetSetting(L"WorkOrderSeq", v, found, err)) return false;
    if (found) seq = _wtoi(v.c_str());
    // never hand out a number that already exists, even after a restore
    for (int guard = 0; guard < 100000; guard++) {
        seq++;
        wstring candidate = Fmt(L"WO-%04d", seq);
        Stmt s(db_, "SELECT 1 FROM WorkOrders WHERE Number=?1 LIMIT 1");
        if (!s.ok()) { err = LastError(); return false; }
        s.Text(1, candidate);
        if (!s.Row()) {
            out = candidate;
            if (!SetSetting(L"WorkOrderSeq", FormatInt(seq), err)) return false;
            return true;
        }
    }
    err = L"تعذر توليد رقم عمل جديد.";
    return false;
}

bool Db::InsertOrder(WorkOrder& o, wstring& err) {
    if (o.id.empty()) o.id = NewId();
    if (o.number.empty()) {
        if (!NextOrderNumber(o.number, err)) return false;
    }
    Stmt s(db_, "INSERT INTO WorkOrders (Id,Number,WorkDate,Shift,Status,EquipmentId,WorkType,Description,"
                "StopReason,Hours,IsDeleted,DeletedAt,CreatedAt,UpdatedAt)"
                " VALUES (?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,0,NULL,?11,?11)");
    if (!s.ok()) { err = LastError(); return false; }
    s.Text(1, o.id); s.Text(2, o.number); s.Text(3, o.date); s.Text(4, o.shift);
    s.Text(5, o.status); s.Text(6, o.equipmentId); s.Text(7, o.workType);
    s.NullableText(8, o.description); s.NullableText(9, o.stopReason); s.Dbl(10, o.hours);
    s.Text(11, NowStamp());
    if (!s.Done()) { err = LastError(); return false; }
    return true;
}

bool Db::UpdateOrder(const WorkOrder& o, wstring& err) {
    Stmt s(db_, "UPDATE WorkOrders SET WorkDate=?2, Shift=?3, Status=?4, EquipmentId=?5, WorkType=?6,"
                " Description=?7, StopReason=?8, Hours=?9, UpdatedAt=?10 WHERE Id=?1");
    if (!s.ok()) { err = LastError(); return false; }
    s.Text(1, o.id); s.Text(2, o.date); s.Text(3, o.shift); s.Text(4, o.status);
    s.Text(5, o.equipmentId); s.Text(6, o.workType); s.NullableText(7, o.description);
    s.NullableText(8, o.stopReason); s.Dbl(9, o.hours); s.Text(10, NowStamp());
    if (!s.Done()) { err = LastError(); return false; }
    return true;
}

static wstring OrderSelect() {
    return wstring(
        L"SELECT w.Id, w.Number, w.WorkDate, COALESCE(w.Shift,''), w.Status, w.EquipmentId,"
        L" COALESCE(e.Name,'—'), w.WorkType, COALESCE(w.Description,''), COALESCE(w.StopReason,''),"
        L" w.Hours, w.IsDeleted,"
        L" (SELECT COUNT(*) FROM WorkOrderPhotos p WHERE p.WorkOrderId=w.Id)"
        L" FROM WorkOrders w LEFT JOIN Equipment e ON e.Id=w.EquipmentId");
}

static WorkOrder RowToOrder(Stmt& s) {
    WorkOrder o;
    o.id = s.T(0); o.number = s.T(1); o.date = s.T(2); o.shift = s.T(3); o.status = s.T(4);
    o.equipmentId = s.T(5); o.equipmentName = s.T(6); o.workType = s.T(7);
    o.description = s.T(8); o.stopReason = s.T(9); o.hours = s.D(10);
    o.deleted = s.I(11) != 0; o.photoCount = s.I(12);
    return o;
}

bool Db::GetOrder(const wstring& id, WorkOrder& out, bool& found, wstring& err) {
    found = false;
    std::string sql = WToUtf8(OrderSelect()) + " WHERE w.Id=?1";
    Stmt s(db_, sql.c_str());
    if (!s.ok()) { err = LastError(); return false; }
    s.Text(1, id);
    if (!s.Row()) {
        if (ReadFailed(s, db_, err)) return false;
        return true;
    }
    out = RowToOrder(s);
    found = true;
    return true;
}

bool Db::LoadOrders(const wstring& from, const wstring& to, const wstring& equipmentId,
                    const wstring& workType, const wstring& status, const wstring& executorId,
                    const wstring& search, bool deletedOnly, vector<WorkOrder>& out, wstring& err) {
    out.clear();
    std::string sql = WToUtf8(OrderSelect());
    sql += deletedOnly ? " WHERE w.IsDeleted=1" : " WHERE w.IsDeleted=0";
    if (!from.empty()) sql += " AND w.WorkDate>='" + WToUtf8(from) + "'";
    if (!to.empty()) sql += " AND w.WorkDate<='" + WToUtf8(to) + "'";
    if (!equipmentId.empty()) sql += " AND w.EquipmentId='" + WToUtf8(equipmentId) + "'";
    if (!workType.empty()) sql += " AND w.WorkType='" + WToUtf8(workType) + "'";
    if (!status.empty()) sql += " AND w.Status='" + WToUtf8(status) + "'";
    if (!executorId.empty()) {
        sql += " AND w.Id IN (SELECT WorkOrderId FROM WorkOrderExecutors WHERE ExecutorId='";
        sql += WToUtf8(executorId) + "')";
    }
    if (!search.empty()) {
        std::string like = "%" + WToUtf8(search) + "%";
        sql += " AND (w.Number LIKE '" + like + "' OR w.Description LIKE '" + like +
               "' OR COALESCE(e.Name,'') LIKE '" + like + "')";
    }
    sql += " ORDER BY w.WorkDate DESC, w.Number DESC";
    Stmt s(db_, sql.c_str());
    if (!s.ok()) { err = LastError(); return false; }
    while (s.Row()) out.push_back(RowToOrder(s));
    return true;
}

bool Db::SetOrderDeleted(const wstring& id, bool deleted, wstring& err) {
    Stmt s(db_, "UPDATE WorkOrders SET IsDeleted=?2, DeletedAt=?3, UpdatedAt=?3 WHERE Id=?1");
    if (!s.ok()) { err = LastError(); return false; }
    s.Text(1, id); s.Int(2, deleted ? 1 : 0); s.NullableText(3, deleted ? NowStamp() : wstring());
    if (!s.Done()) { err = LastError(); return false; }
    return true;
}

bool Db::GetDayStats(const wstring& date, DayStats& out, wstring& err) {
    out = DayStats();
    Stmt s(db_, "SELECT COUNT(*), SUM(Status=?2), SUM(Status=?3), SUM(Status=?4) FROM WorkOrders"
                " WHERE WorkDate=?1 AND IsDeleted=0");
    if (!s.ok()) { err = LastError(); return false; }
    s.Text(1, date); s.Text(2, kStatusDone); s.Text(3, kStatusRunning); s.Text(4, kStatusStopped);
    if (s.Row()) {
        out.total = s.I(0); out.done = s.I(1); out.running = s.I(2); out.stopped = s.I(3);
    }
    return true;
}

bool Db::OrderNumbersForDate(const wstring& date, vector<wstring>& out, wstring& err) {
    out.clear();
    Stmt s(db_, "SELECT Number FROM WorkOrders WHERE WorkDate=?1 AND IsDeleted=0 ORDER BY Number");
    if (!s.ok()) { err = LastError(); return false; }
    s.Text(1, date);
    while (s.Row()) out.push_back(s.T(0));
    return true;
}

bool Db::SetOrderExecutors(const wstring& orderId, const vector<wstring>& ids, wstring& err) {
    {
        Stmt d(db_, "DELETE FROM WorkOrderExecutors WHERE WorkOrderId=?1");
        if (!d.ok()) { err = LastError(); return false; }
        d.Text(1, orderId);
        if (!d.Done()) { err = LastError(); return false; }
    }
    for (size_t i = 0; i < ids.size(); i++) {
        Stmt s(db_, "INSERT OR IGNORE INTO WorkOrderExecutors (WorkOrderId, ExecutorId) VALUES (?1,?2)");
        if (!s.ok()) { err = LastError(); return false; }
        s.Text(1, orderId); s.Text(2, ids[i]);
        if (!s.Done()) { err = LastError(); return false; }
    }
    return true;
}

bool Db::OrderExecutors(const wstring& orderId, vector<wstring>& ids, vector<wstring>& names, wstring& err) {
    ids.clear();
    names.clear();
    Stmt s(db_, "SELECT x.ExecutorId, COALESCE(e.Name,'') FROM WorkOrderExecutors x"
                " LEFT JOIN Executors e ON e.Id=x.ExecutorId WHERE x.WorkOrderId=?1 ORDER BY e.Name");
    if (!s.ok()) { err = LastError(); return false; }
    s.Text(1, orderId);
    while (s.Row()) { ids.push_back(s.T(0)); names.push_back(s.T(1)); }
    return true;
}

bool Db::AddPhoto(PhotoRec& p, wstring& err) {
    if (p.id.empty()) p.id = NewId();
    Stmt s(db_, "INSERT INTO WorkOrderPhotos (Id,WorkOrderId,FileName,AddedAt) VALUES (?1,?2,?3,?4)");
    if (!s.ok()) { err = LastError(); return false; }
    s.Text(1, p.id); s.Text(2, p.orderId); s.Text(3, p.fileName); s.Text(4, NowStamp());
    if (!s.Done()) { err = LastError(); return false; }
    return true;
}

bool Db::LoadPhotos(const wstring& orderId, vector<PhotoRec>& out, wstring& err) {
    out.clear();
    Stmt s(db_, "SELECT Id, WorkOrderId, FileName, AddedAt FROM WorkOrderPhotos"
                " WHERE WorkOrderId=?1 ORDER BY AddedAt");
    if (!s.ok()) { err = LastError(); return false; }
    s.Text(1, orderId);
    while (s.Row()) {
        PhotoRec p;
        p.id = s.T(0); p.orderId = s.T(1); p.fileName = s.T(2); p.addedAt = s.T(3);
        out.push_back(p);
    }
    return true;
}

bool Db::DeletePhoto(const wstring& id, wstring& err) {
    Stmt s(db_, "DELETE FROM WorkOrderPhotos WHERE Id=?1");
    if (!s.ok()) { err = LastError(); return false; }
    s.Text(1, id);
    if (!s.Done()) { err = LastError(); return false; }
    return true;
}

// ---------------- day notes (a day with no work) ----------------
bool Db::GetDayNote(const wstring& date, DayNote& out, wstring& err) {
    out = DayNote();
    Stmt s(db_, "SELECT WorkDate, Kind, COALESCE(Note,'') FROM DayNotes WHERE WorkDate=?1");
    if (!s.ok()) { err = LastError(); return false; }
    s.Text(1, date);
    if (!s.Row()) return true;
    out.date = s.T(0); out.kind = s.T(1); out.note = s.T(2);
    out.exists = true;
    return true;
}

bool Db::SetDayNote(const DayNote& n, wstring& err) {
    Stmt s(db_, "INSERT OR REPLACE INTO DayNotes (WorkDate,Kind,Note,CreatedAt) VALUES (?1,?2,?3,?4)");
    if (!s.ok()) { err = LastError(); return false; }
    s.Text(1, n.date); s.Text(2, n.kind); s.NullableText(3, n.note); s.Text(4, NowStamp());
    if (!s.Done()) { err = LastError(); return false; }
    return true;
}

bool Db::ClearDayNote(const wstring& date, wstring& err) {
    Stmt s(db_, "DELETE FROM DayNotes WHERE WorkDate=?1");
    if (!s.ok()) { err = LastError(); return false; }
    s.Text(1, date);
    if (!s.Done()) { err = LastError(); return false; }
    return true;
}

bool Db::LoadDayNotes(const wstring& from, const wstring& to, vector<DayNote>& out, wstring& err) {
    out.clear();
    Stmt s(db_, "SELECT WorkDate, Kind, COALESCE(Note,'') FROM DayNotes"
                " WHERE WorkDate>=?1 AND WorkDate<=?2 ORDER BY WorkDate");
    if (!s.ok()) { err = LastError(); return false; }
    s.Text(1, from); s.Text(2, to);
    while (s.Row()) {
        DayNote n;
        n.date = s.T(0); n.kind = s.T(1); n.note = s.T(2);
        n.exists = true;
        out.push_back(n);
    }
    return true;
}

// ---------------- hidden change history ----------------
bool Db::AddChange(const wstring& orderId, const wstring& field, const wstring& oldValue,
                   const wstring& newValue, wstring& err) {
    Stmt s(db_, "INSERT INTO ChangeLog (WorkOrderId,Field,OldValue,NewValue,ChangedAt)"
                " VALUES (?1,?2,?3,?4,?5)");
    if (!s.ok()) { err = LastError(); return false; }
    s.Text(1, orderId); s.Text(2, field); s.NullableText(3, oldValue);
    s.NullableText(4, newValue); s.Text(5, NowStamp());
    if (!s.Done()) { err = LastError(); return false; }
    return true;
}

bool Db::LoadChanges(const wstring& orderId, vector<ChangeRec>& out, wstring& err) {
    out.clear();
    Stmt s(db_, "SELECT ChangedAt, Field, COALESCE(OldValue,''), COALESCE(NewValue,'') FROM ChangeLog"
                " WHERE WorkOrderId=?1 ORDER BY Id");
    if (!s.ok()) { err = LastError(); return false; }
    s.Text(1, orderId);
    while (s.Row()) {
        ChangeRec c;
        c.at = s.T(0); c.field = s.T(1); c.oldValue = s.T(2); c.newValue = s.T(3);
        out.push_back(c);
    }
    return true;
}

// ---------------- audit + settings ----------------
bool Db::AddAudit(const wstring& action, const wstring& detail, wstring& err) {
    Stmt s(db_, "INSERT INTO AuditLog (CreatedAt,Action,Detail) VALUES (?1,?2,?3)");
    if (!s.ok()) { err = LastError(); return false; }
    s.Text(1, NowStamp()); s.Text(2, action); s.NullableText(3, detail);
    if (!s.Done()) { err = LastError(); return false; }
    return true;
}

bool Db::LoadAudit(int limit, vector<AuditEntry>& out, wstring& err) {
    out.clear();
    Stmt s(db_, "SELECT CreatedAt, Action, COALESCE(Detail,'') FROM AuditLog ORDER BY Id DESC LIMIT ?1");
    if (!s.ok()) { err = LastError(); return false; }
    s.Int(1, limit);
    while (s.Row()) {
        AuditEntry a;
        a.at = s.T(0); a.action = s.T(1); a.detail = s.T(2);
        out.push_back(a);
    }
    return true;
}

bool Db::GetSetting(const wstring& key, wstring& value, bool& found, wstring& err) {
    found = false;
    Stmt s(db_, "SELECT Value FROM Settings WHERE Key=?1");
    if (!s.ok()) { err = LastError(); return false; }
    s.Text(1, key);
    if (!s.Row()) return true;
    value = s.T(0);
    found = true;
    return true;
}

bool Db::SetSetting(const wstring& key, const wstring& value, wstring& err) {
    Stmt s(db_, "INSERT OR REPLACE INTO Settings (Key,Value) VALUES (?1,?2)");
    if (!s.ok()) { err = LastError(); return false; }
    s.Text(1, key); s.Text(2, value);
    if (!s.Done()) { err = LastError(); return false; }
    return true;
}

bool Db::QueryRows(const std::string& sql, vector<vector<wstring> >& out, wstring& err) {
    out.clear();
    Stmt s(db_, sql.c_str());
    if (!s.ok()) { err = LastError(); return false; }
    int n = s.Cols();
    while (s.Row()) {
        vector<wstring> row;
        for (int i = 0; i < n; i++) row.push_back(s.T(i));
        out.push_back(row);
    }
    return true;
}

bool Db::CountRows(const char* table, int& out, wstring& err) {
    out = 0;
    std::string sql = "SELECT COUNT(*) FROM ";
    sql += table;
    Stmt s(db_, sql.c_str());
    if (!s.ok()) { err = LastError(); return false; }
    if (s.Row()) out = s.I(0);
    return true;
}
