#include "models.h"

const wchar_t* kStatusDone = L"مكتمل";
const wchar_t* kStatusRunning = L"جارٍ";
const wchar_t* kStatusStopped = L"متوقف";

const wchar_t* kTypePreventive = L"وقائي";
const wchar_t* kTypeCorrective = L"علاجي";
const wchar_t* kTypeTest = L"اختبار";
const wchar_t* kTypeInspection = L"فحص";
const wchar_t* kTypeModification = L"تعديل";

const wchar_t* kDayEmergency = L"طوارئ";
const wchar_t* kDayHoliday = L"عطلة";

const wchar_t* kEqRunning = L"تشغيل";
const wchar_t* kEqMaintenance = L"صيانة";
const wchar_t* kEqStopped = L"متوقفة";

vector<wstring> AllStatuses() {
    vector<wstring> v;
    v.push_back(kStatusDone);
    v.push_back(kStatusRunning);
    v.push_back(kStatusStopped);
    return v;
}

vector<wstring> AllWorkTypes() {
    vector<wstring> v;
    v.push_back(kTypePreventive);
    v.push_back(kTypeCorrective);
    v.push_back(kTypeTest);
    v.push_back(kTypeInspection);
    v.push_back(kTypeModification);
    return v;
}

vector<wstring> AllDayKinds() {
    vector<wstring> v;
    v.push_back(kDayEmergency);
    v.push_back(kDayHoliday);
    return v;
}

vector<wstring> AllEquipmentStates() {
    vector<wstring> v;
    v.push_back(kEqRunning);
    v.push_back(kEqMaintenance);
    v.push_back(kEqStopped);
    return v;
}

vector<wstring> DefaultShiftNames() {
    vector<wstring> v;
    v.push_back(L"صباحية A");
    v.push_back(L"مسائية");
    v.push_back(L"ليلية");
    return v;
}
