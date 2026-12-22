#pragma once
#include "app.h"

// ---------- fixed Arabic value lists (identical everywhere in the app) ----------
extern const wchar_t* kStatusDone;        // مكتمل
extern const wchar_t* kStatusRunning;     // جارٍ
extern const wchar_t* kStatusStopped;     // متوقف

extern const wchar_t* kTypePreventive;    // وقائي
extern const wchar_t* kTypeCorrective;    // علاجي
extern const wchar_t* kTypeTest;          // اختبار
extern const wchar_t* kTypeInspection;    // فحص
extern const wchar_t* kTypeModification;  // تعديل

extern const wchar_t* kDayEmergency;      // طوارئ
extern const wchar_t* kDayHoliday;        // عطلة

extern const wchar_t* kEqRunning;         // تشغيل
extern const wchar_t* kEqMaintenance;     // صيانة
extern const wchar_t* kEqStopped;         // متوقفة

vector<wstring> AllStatuses();
vector<wstring> AllWorkTypes();
vector<wstring> AllDayKinds();
vector<wstring> AllEquipmentStates();
vector<wstring> DefaultShiftNames();

const int kMaxPhotos = 6;

struct Equipment {
    wstring id, code, name, type, power, voltage, location;
    wstring commissionDate;   // ISO or empty
    wstring state;            // تشغيل / صيانة / متوقفة
    wstring lastTestDate;     // آخر اختبار دوري (derived from work orders of type اختبار)
    int orderCount = 0;
    wstring lastOrderDate;
};

struct Executor {
    wstring id, name;
    bool active = true;
};

struct WorkOrder {
    wstring id, number, date, shift, status;
    wstring equipmentId, equipmentName;
    wstring workType, description, stopReason;
    double hours = 0;
    vector<wstring> executorIds;
    vector<wstring> executorNames;
    int photoCount = 0;
    wstring createdAt, updatedAt;
    bool deleted = false;
};

struct PhotoRec {
    wstring id, orderId, fileName, addedAt;
};

struct DayNote {
    wstring date, kind, note;
    bool exists = false;
};

struct ReportRow {
    vector<wstring> cells;
};

struct AuditEntry {
    wstring at, action, detail;
};

// hidden change history: the old value and the change time are stored for every
// edit, and are never shown anywhere in the interface.
struct ChangeRec {
    wstring at, field, oldValue, newValue;
};

struct DayStats {
    int total = 0, done = 0, running = 0, stopped = 0;
};
