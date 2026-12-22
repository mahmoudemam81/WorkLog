#include "business.h"
#include "sqlite3.h"

namespace {

bool CopyFolderContents(const wstring& fromDir, const wstring& toDir) {
    if (!EnsureFolder(toDir)) return false;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((fromDir + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return true;   // nothing to copy
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        wstring src = fromDir + L"\\" + fd.cFileName;
        wstring dst = toDir + L"\\" + fd.cFileName;
        CopyFileW(src.c_str(), dst.c_str(), FALSE);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return true;
}

}  // namespace

// A consistent copy of the live database through SQLite's own backup API, so the
// copy is never taken in the middle of a write. The photo files that belong to the
// records are copied next to it, in a folder with the same name as the backup file.
bool biz::ExportBackup(Db& db, const wstring& path, wstring& err) {
    sqlite3* dst = nullptr;
    std::string p = WToUtf8(path);
    if (sqlite3_open_v2(p.c_str(), &dst, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr) != SQLITE_OK) {
        err = Fmt(L"تعذر إنشاء ملف النسخة الاحتياطية: %s", path.c_str());
        if (dst) sqlite3_close(dst);
        return false;
    }
    sqlite3_backup* bk = sqlite3_backup_init(dst, "main", db.raw(), "main");
    if (!bk) {
        err = L"تعذر بدء النسخ الاحتياطي.";
        sqlite3_close(dst);
        return false;
    }
    int rc = sqlite3_backup_step(bk, -1);
    sqlite3_backup_finish(bk);
    sqlite3_close(dst);
    if (rc != SQLITE_DONE && rc != SQLITE_OK) {
        err = L"لم يكتمل النسخ الاحتياطي.";
        return false;
    }
    wstring folder = ExeFolder();
    wstring photos = JoinPath(JoinPath(folder, L"data"), L"photos");
    wstring target = path;
    size_t dot = target.find_last_of(L'.');
    if (dot != wstring::npos) target = target.substr(0, dot);
    CopyFolderContents(photos, target + L"-photos");
    return true;
}

// Checks a backup file before it is restored: readable, not corrupt, and carrying
// this program's tables.
bool biz::ValidateBackupFile(const wstring& path, wstring& err) {
    sqlite3* db = nullptr;
    std::string p = WToUtf8(path);
    if (sqlite3_open_v2(p.c_str(), &db, SQLITE_OPEN_READONLY, nullptr) != SQLITE_OK) {
        err = L"تعذر فتح ملف النسخة الاحتياطية.";
        if (db) sqlite3_close(db);
        return false;
    }
    bool ok = false;
    sqlite3_stmt* st = nullptr;
    if (sqlite3_prepare_v2(db, "PRAGMA quick_check;", -1, &st, nullptr) == SQLITE_OK && st) {
        if (sqlite3_step(st) == SQLITE_ROW) {
            const unsigned char* t = sqlite3_column_text(st, 0);
            ok = t && std::string((const char*)t) == "ok";
        }
        sqlite3_finalize(st);
    }
    if (!ok) {
        err = L"ملف النسخة الاحتياطية غير سليم.";
        sqlite3_close(db);
        return false;
    }
    st = nullptr;
    ok = false;
    if (sqlite3_prepare_v2(db, "SELECT 1 FROM sqlite_master WHERE type='table' AND name='WorkOrders'",
                           -1, &st, nullptr) == SQLITE_OK && st) {
        ok = (sqlite3_step(st) == SQLITE_ROW);
        sqlite3_finalize(st);
    }
    sqlite3_close(db);
    if (!ok) {
        err = L"الملف مش نسخة احتياطية من هذا البرنامج.";
        return false;
    }
    return true;
}

// Puts the photo files that were saved beside a backup back into data\photos, so a
// restore on a fresh folder (a new machine, a new flash drive) brings the images
// with it and not only the database rows.
bool biz::RestoreBackupPhotos(const wstring& backupPath, wstring& err) {
    wstring folder = ExeFolder();
    wstring photos = JoinPath(JoinPath(folder, L"data"), L"photos");
    wstring target = backupPath;
    size_t dot = target.find_last_of(L'.');
    if (dot != wstring::npos) target = target.substr(0, dot);
    wstring from = target + L"-photos";
    if (GetFileAttributesW(from.c_str()) == INVALID_FILE_ATTRIBUTES) return true;  // this backup carried no photos
    if (!EnsureFolder(photos)) { err = L"تعذر إنشاء مجلد الصور."; return false; }
    if (!CopyFolderContents(from, photos)) { err = L"تعذر نسخ الصور من النسخة الاحتياطية."; return false; }
    return true;
}
