#pragma once
#include "app.h"
#include "models.h"
#include "db.h"
#include "business.h"
#include "theme.h"

namespace ui {

struct Rect {
    int x, y, w, h;
    Rect() : x(0), y(0), w(0), h(0) {}
    Rect(int X, int Y, int W, int H) : x(X), y(Y), w(W), h(H) {}
    bool Has(int px, int py) const { return px >= x && py >= y && px < x + w && py < y + h; }
    int right() const { return x + w; }
    int bottom() const { return y + h; }
};

enum { AL_RIGHT = 0, AL_CENTER = 1, AL_LEFT = 2 };
enum { VA_CENTER = 0, VA_TOP = 1 };

enum ScreenId {
    SC_HOME = 0, SC_NEW, SC_LOG, SC_EQUIPMENT, SC_SETTINGS, SC_REPORTS, SC_COUNT
};

// widget ids
enum {
    ID_TAB0 = 1000,
    // لوحة اليوم
    ID_HOME_PREV = 1100, ID_HOME_NEXT = 1101, ID_HOME_TODAY = 1102, ID_HOME_DATE = 1103,
    ID_HOME_NEW = 1110, ID_HOME_NOWORK = 1111, ID_HOME_PRINT = 1112, ID_HOME_CSV = 1113,
    ID_HOME_ROW = 1114, ID_HOME_DELETE = 1115, ID_HOME_PDF = 1116,
    // تسجيل عمل
    ID_NEW_DATE = 1200, ID_NEW_DATE_NEXT = 1201, ID_NEW_SHIFT = 1202, ID_NEW_STATUS = 1203,
    ID_NEW_EQUIP = 1204, ID_NEW_TYPE = 1205, ID_NEW_DESC = 1206, ID_NEW_HOURS = 1207,
    ID_NEW_STOP = 1208, ID_NEW_EXEC = 1209, ID_NEW_PHOTOS = 1210, ID_NEW_SAVE = 1211,
    ID_NEW_CLEAR = 1212,
    // سجل الأعمال
    ID_LOG_FROM = 1300, ID_LOG_TO = 1301, ID_LOG_EQUIP = 1302, ID_LOG_TYPE = 1303,
    ID_LOG_STATUS = 1304, ID_LOG_EXEC = 1305, ID_LOG_SEARCH = 1306,
    ID_LOG_PREV = 1310, ID_LOG_NEXT = 1311, ID_LOG_CSV = 1312, ID_LOG_PRINT = 1313,
    ID_LOG_EDIT = 1314, ID_LOG_DELETE = 1315, ID_LOG_RESTORE = 1316, ID_LOG_TRASH = 1317,
    ID_LOG_PDF = 1318,
    // تاريخ المعدة
    ID_EQ_PICK = 1400, ID_EQ_NEXT = 1401, ID_EQ_PREV = 1402, ID_EQ_HISTORY = 1403,
    // الإعدادات
    ID_SET_EXEC_ADD = 1500, ID_SET_EXEC_DEL = 1501, ID_SET_EQ_ADD = 1502, ID_SET_EQ_EDIT = 1503,
    ID_SET_EQ_DEL = 1504, ID_SET_SHIFT_ADD = 1505, ID_SET_SHIFT_DEL = 1506,
    ID_SET_SHIFT_EDIT = 1507, ID_SET_EXEC_EDIT = 1508,
    ID_SET_BACKUP = 1510, ID_SET_RESTORE = 1511,
    // التقارير
    ID_REP_DATE = 1600, ID_REP_PREV = 1601, ID_REP_NEXT = 1602, ID_REP_TODAY = 1603,
    ID_REP_PRINT = 1610, ID_REP_CSV = 1611, ID_REP_PDF = 1612
};

struct Button {
    int id;
    Rect r;
    wstring label;
    int kind;      // 0 primary, 1 secondary, 2 danger, 3 ghost
    bool enabled;
    Button() : id(0), kind(0), enabled(true) {}
};

struct Field {
    int id;
    HWND hwnd;
    Rect r;
    wstring value;
    Field() : id(0), hwnd(nullptr) {}
};

struct Column {
    wstring title;
    int width;
    int align;
    Column() : width(100), align(AL_RIGHT) {}
    Column(const wstring& t, int w, int a) : title(t), width(w), align(a) {}
};

struct Table {
    Rect area;
    vector<Column> cols;
    int headerH, rowH, scroll, hover, sel, rowCount;
    Table() : headerH(38), rowH(34), scroll(0), hover(-1), sel(-1), rowCount(0) {}
    void Set(const Rect& r, const vector<Column>& c, int hh, int rh);
    int RowsVisible() const;
    int ColX(int col) const;
    int ColW(int col) const;
    Rect HeaderRect() const;
    Rect RowRect(int row) const;
    Rect CellRect(int row, int col) const;
    int RowAt(int px, int py) const;
    int ColAt(int px, int py) const;
    void Clamp();
};

struct App {
    HWND hwnd;
    HINSTANCE inst;
    int dpi;
    double scale;
    int width, height;
    int screen;
    Db db;
    wstring dbPath;
    wstring dataFolder;
    wstring statusMsg;

    // fonts
    Gdiplus::Font* fBody;
    Gdiplus::Font* fSmall;
    Gdiplus::Font* fBold;
    Gdiplus::Font* fTitle;
    Gdiplus::Font* fNum;
    Gdiplus::Font* fTab;
    Gdiplus::Font* fHuge;

    vector<Button> buttons;
    vector<Field> fields;
    int hotButton;
    Table table;

    // shared lists
    vector<Equipment> equipment;
    vector<Executor> executors;
    vector<wstring> shifts;

    // لوحة اليوم
    wstring homeDate;
    vector<WorkOrder> homeOrders;
    DayStats homeStats;
    DayNote homeNote;
    int homeSel;

    // تسجيل / تعديل عمل
    wstring formId;          // empty = new order
    wstring formNumber;
    wstring formDate, formShift, formStatus, formEquipmentId, formType, formDesc, formStop;
    wstring formHours;
    vector<wstring> formExecutors;
    vector<PhotoRec> formPhotos;

    // سجل الأعمال
    wstring logFrom, logTo, logEquipId, logType, logStatus, logExecId, logSearch;
    bool logTrash;
    vector<WorkOrder> logRows;
    int logPage, logPageSize, logSel;

    // تاريخ المعدة
    wstring eqId;
    Equipment eqCard;
    vector<WorkOrder> eqHistory;
    int eqHistoryCount;
    wstring eqLastWork, eqLastTest;

    // التقارير
    wstring repDate;
    biz::ReportData report;

    // settings / backup
    vector<AuditEntry> audit;
    int countEquipment, countOrders, countExecutors, countDeleted;

    // settings tables live here so a selected row survives every repaint
    Table setEqTable, setExecTable, setShiftTable;
    int setFocus;                 // 0 = equipment, 1 = executors, 2 = shifts

    // a modal window captures itself to this path and closes (--dialogshots)
    wstring dialogShot;
    bool formKeep;               // true when the form was opened on purpose (new/edit)

    // test mode: no modal UI, deterministic answers (used by --uitest in CI)
    bool testMode;
    int testDropdownIndex;
    wstring testInputValue;
    bool testDialogOk;
    wstring testLastMessage;

    App();
};

App& A();

// lifecycle
bool Start(HINSTANCE inst, const wstring& dataFolder, bool showWindow = true);
int  RunMessageLoop();
void Shutdown();
void SaveScreenshots(const wstring& folder);
void RenderScreenToPng(const wstring& path);
bool CaptureWindow(const wstring& path);
bool CaptureWindowTo(HWND hwnd, const wstring& path);
void PumpFor(int ms);
HFONT GetUiFont();

// painting / layout
void Paint(HWND hwnd);
void LayoutAll();
void DrawFrame(Gdiplus::Graphics& g);
void DrawContent(Gdiplus::Graphics& g);
void LayoutScreen(int screen);
void LoadReports();
bool ShowInputBox(HWND parent, const wstring& title, wstring& value);
int TabAt(int x, int y);
Rect TabRect(int i);
void ComputeFrame();          // one place computes the header + tab geometry

// screens
void DrawHome(Gdiplus::Graphics& g);
void DrawNewOrder(Gdiplus::Graphics& g);
void DrawLog(Gdiplus::Graphics& g);
void DrawEquipment(Gdiplus::Graphics& g);
void DrawSettings(Gdiplus::Graphics& g);
void DrawReports(Gdiplus::Graphics& g);

// data
void LoadHome();
void LoadLog();
void LoadEquipmentList();
void LoadSettings();
void LoadReport();
void LoadAudit();
void ReloadCurrent();
void LoadAllLists();

// interaction
void OnClick(int x, int y, bool right);
int HitTestId(int x, int y);   // the button under a point, the same rule OnClick uses
void OnDoubleClick(int x, int y);
void OnMouseMove(int x, int y);
void OnWheel(int delta);
void Navigate(int screen);
void RunCommand(int id);
void SetStatus(const wstring& msg);
void OnFieldChanged(int id);

// widgets
void ClearWidgets();
void AddButton(int id, const Rect& r, const wstring& label, int kind, bool enabled = true);
void AddField(int id, const Rect& r, const wstring& value, bool password = false, bool multiline = false);
void AddCombo(int id, const Rect& r, const wstring& value);   // read-only field that opens a list
wstring FieldValue(int id);
void SetFieldValue(int id, const wstring& v);
void SyncFields();
void DestroyFields();

// drawing helpers
int S(int v);
Gdiplus::Color C(int r, int g, int b);
Gdiplus::Color CA(int r, int g, int b, int a);
void FillRound(Gdiplus::Graphics& g, const Rect& r, int radius, const Gdiplus::Color& c);
void StrokeRound(Gdiplus::Graphics& g, const Rect& r, int radius, const Gdiplus::Color& c, float width);
void FillRect(Gdiplus::Graphics& g, const Rect& r, const Gdiplus::Color& c);
void DrawStr(Gdiplus::Graphics& g, const wstring& s, const Rect& r, Gdiplus::Font* f,
             const Gdiplus::Color& c, int align, int valign = VA_CENTER);
// on-screen text quality. The whole interface draws its text with
// Graphics::DrawString, so this one hint decides how every label, table cell and
// dialog looks. --textmode picks a variant (used to compare them side by side).
void SetTextQuality(Gdiplus::Graphics& g);
void SetTextMode(int mode);
void SetShotSize(int w, int h);

void DrawStrWrap(Gdiplus::Graphics& g, const wstring& s, const Rect& r, Gdiplus::Font* f,
                 const Gdiplus::Color& c, int align, int valign = VA_CENTER);
void DrawPill(Gdiplus::Graphics& g, const Rect& cell, const wstring& text,
              const Gdiplus::Color& bg, const Gdiplus::Color& fg, const Gdiplus::Color& border);
void DrawStatusPill(Gdiplus::Graphics& g, const Rect& cell, const wstring& status);
void DrawTypePill(Gdiplus::Graphics& g, const Rect& cell, const wstring& type);
void DrawTableCard(Gdiplus::Graphics& g, const Table& t);
void DrawEmptyRow(Gdiplus::Graphics& g, const Table& t, const wstring& text);
void DrawButton(Gdiplus::Graphics& g, const Button& b, bool hot);
bool HasArabic(const wstring& s);

// dropdown
void ShowDropdown(const Rect& anchor, const vector<wstring>& items, int current,
                  std::function<void(int)> cb);
void ShowDropdownKeys(const Rect& anchor, const vector<wstring>& items, const vector<wstring>& keys,
                      const wstring& currentKey, std::function<void(int)> cb);
void ShowMultiSelect(const Rect& anchor, const vector<wstring>& items, const vector<wstring>& keys,
                     const vector<wstring>& selected, std::function<void(const vector<wstring>&)> cb);

// every dropdown: its item list, the text the field shows, and the one place a
// choice is applied (state + relabel + repaint)
vector<wstring> DropdownItems(int id);
wstring DropdownLabel(int id);
void ApplyChoice(int id, int idx);
void RefreshChoice();

// settings: which row is selected in each of the three lists
void SelectSettingsRow(int section, int row);
void StartBlankOrder();          // clears the work form back to a new order

// dialogs
struct FormField {
    int id;
    wstring label;
    int type;            // 0 text, 1 dropdown, 2 date, 3 number
    wstring value;
    vector<wstring> items;
    vector<wstring> keys;
    Rect labelRect;
    Rect boxRect;
    HWND hwnd;
    FormField() : id(0), type(0), hwnd(nullptr) {}
};
bool ShowFormDialog(HWND parent, const wstring& title, vector<FormField>& fields, wstring& errMsg);
bool ShowDatePicker(HWND parent, const wstring& currentIso, wstring& outIso);
void DialogSizeForClient(DWORD style, DWORD exStyle, int clientW, int clientH, int& winW, int& winH);
void ComputeFormRects(int fieldCount, int clientW, int clientH, vector<Rect>& boxes,
                      Rect& okRect, Rect& cancelRect);
void ShowOrderDetails(HWND parent, const WorkOrder& o, bool& editRequested, bool& deleteRequested);

// actions
void ActNewOrder();
void ActEditSelectedOrder();
void ActSaveOrder();
void ActClearForm();
bool WriteReportPdf(const wstring& path, const biz::ReportDoc& doc, wstring& err);
bool WriteXlsxReport(const wstring& path, const biz::ReportDoc& doc, const wstring& periodLabel,
                     const wstring& fromIso, const wstring& toIso, wstring& err);
void ActExportXlsx();
void ActSavePdf();
void ActDeleteSelectedOrder();
void ActDeleteSelectedHomeOrder();
void ActDeleteOrderById(const wstring& id, const wstring& number);
void ActRestoreSelectedOrder();
void ActMarkDayNoWork();
void ActHomePrint();
void ActLogPrint();
void ActReportPrint();
void ActEquipmentAdd();
void ActEquipmentEdit();
void ActEquipmentDelete();
void ActExecutorAdd();
void ActExecutorEdit();
void ActExecutorDelete();
void ActShiftAdd();
void ActShiftEdit();
void ActShiftDelete();
void ActBackup();
void ActRestore();

// misc
bool SaveFileDialog(HWND owner, const wstring& title, const wstring& defaultName,
                    const wchar_t* filter, wstring& outPath);
bool OpenFileDialog(HWND owner, const wstring& title, const wchar_t* filter, wstring& outPath);
void InfoBox(const wstring& text);
void ErrorBox(const wstring& text);
bool AskBox(const wstring& text);

// ---- UI self test (runs inside the exe with --uitest) ----
void SetTestMode(bool on);
void SetTestDropdownIndex(int idx);
void SetTestInput(const wstring& v);
int RunUiSelfTests(const wstring& reportPath, wstring& out);

}  // namespace ui
