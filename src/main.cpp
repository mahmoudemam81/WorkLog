#include "ui.h"

using namespace ui;

// Demo data used only by the screenshot mode, so the shots show a real, filled app.
static void SeedDemoData() {
    App& a = A();
    wstring err;
    vector<Executor> existing;
    a.db.LoadExecutors(existing, err);
    if (existing.empty()) {
        const wchar_t* names[5] = { L"أحمد سامي عبد الله", L"مصطفى كامل حسن", L"كريم فؤاد محمود",
                                    L"عمرو طارق زكي", L"ياسمين عادل رشاد" };
        for (int i = 0; i < 5; i++) {
            Executor e;
            e.name = names[i];
            a.db.InsertExecutor(e, err);
        }
    }
    vector<WorkOrder> today;
    a.db.LoadOrders(TodayIso(), TodayIso(), L"", L"", L"", L"", L"", false, today, err);
    if (!today.empty()) return;
    a.db.LoadEquipment(a.equipment, err);
    a.db.LoadExecutors(a.executors, err);
    a.db.LoadShifts(a.shifts, err);
    if (a.equipment.size() < 8) return;

    struct Demo {
        int eq; const wchar_t* type; const wchar_t* status; const wchar_t* shift;
        const wchar_t* desc; const wchar_t* stop; double hours; int execs[2];
    };
    Demo demo[5] = {
        { 0, L"وقائي", L"مكتمل", L"صباحية A", L"تغيير زيت وفحص مستوى العزل للمحول الرئيسى للوحدة 6", L"", 4.0, { 0, 1 } },
        { 4, L"اختبار", L"مكتمل", L"صباحية A", L"اختبار دوري لمحول الربط 1 — النتائج مطابقة", L"", 2.5, { 2, 0 } },
        { 7, L"علاجي", L"متوقف", L"مسائية", L"ارتفاع حرارة في وصلة دائرة كفر الزيات 1", L"انتظار قطع الغيار من المخزن المركزي", 3.0, { 1, 3 } },
        { 10, L"فحص", L"جارٍ", L"مسائية", L"فحص ميكانيكي لقاطع GCB 6 بعد التشغيل", L"", 1.5, { 3, 4 } },
        { 2, L"تعديل", L"مكتمل", L"ليلية", L"تعديل مسار كابلات التحكم في المحول المساعد للوحدة 6", L"", 5.0, { 4, 0 } }
    };
    for (int i = 0; i < 5; i++) {
        biz::OrderInput in;
        in.date = TodayIso();
        in.shift = demo[i].shift;
        in.status = demo[i].status;
        in.equipmentId = a.equipment[demo[i].eq].id;
        in.workType = demo[i].type;
        in.description = demo[i].desc;
        in.stopReason = demo[i].stop;
        in.hours = demo[i].hours;
        for (int k = 0; k < 2; k++) {
            int idx = demo[i].execs[k];
            if (idx < (int)a.executors.size()) in.executorIds.push_back(a.executors[idx].id);
        }
        wstring serr, smsg;
        biz::SaveOrder(a.db, in, serr, smsg);
    }
    // a past day with a couple of works, so the log and the equipment history are not empty
    wstring past = AddDaysIso(TodayIso(), -2);
    while (IsWeekendIso(past)) past = AddDaysIso(past, -1);
    biz::OrderInput p1;
    p1.date = past;
    p1.shift = L"صباحية A";
    p1.status = kStatusDone;
    p1.equipmentId = a.equipment[5].id;
    p1.workType = kTypePreventive;
    p1.description = L"صيانة وقائية لمحول الربط 2 — تنظيف وربط الأطراف";
    p1.hours = 3.5;
    if (!a.executors.empty()) p1.executorIds.push_back(a.executors[0].id);
    wstring serr, smsg;
    biz::SaveOrder(a.db, p1, serr, smsg);
    // one day marked as a holiday (no work), three days back
    wstring off = AddDaysIso(TodayIso(), -3);
    biz::MarkDayNoWork(a.db, off, kDayHoliday, serr, smsg);
    a.db.AddAudit(L"تهيئة بيانات تجريبية", L"تشغيل وضع لقطات الشاشة", err);
}

static void RunScreenshots(const wstring& folder) {
    App& a = A();
    SeedDemoData();
    a.homeDate = TodayIso();
    a.repDate = TodayIso();
    a.logFrom = Fmt(L"%04d-01-01", _wtoi(YearOfIso(TodayIso()).c_str()));
    a.logTo = TodayIso();
    LoadAllLists();
    SaveScreenshots(folder);
    // a second shot of the daily sheet at a past working day, to prove the date,
    // the weekday and the header all follow the selection
    wstring other = AddDaysIso(TodayIso(), -4);
    while (IsWeekendIso(other)) other = AddDaysIso(other, -1);
    a.homeDate = other;
    Navigate(SC_HOME);
    LoadHome();
    LayoutScreen(SC_HOME);
    RenderScreenToPng(JoinPath(folder, L"screen-1-date.png"));
    // and the equipment history of a machine that has works
    a.homeDate = TodayIso();
    Navigate(SC_EQUIPMENT);
    LoadEquipmentList();
    LayoutScreen(SC_EQUIPMENT);
    RenderScreenToPng(JoinPath(folder, L"screen-4-equipment.png"));
}

static int ScreenFromArg(const wstring& s) {
    if (s == L"home") return SC_HOME;
    if (s == L"new") return SC_NEW;
    if (s == L"log") return SC_LOG;
    if (s == L"equipment") return SC_EQUIPMENT;
    if (s == L"settings") return SC_SETTINGS;
    if (s == L"reports") return SC_REPORTS;
    return SC_HOME;
}

static bool ScreenSizeFromArg(const wstring& s, int& w, int& h) {
    size_t x = s.find(L'x');
    if (x == wstring::npos) x = s.find(L'X');
    if (x == wstring::npos) return false;
    w = (int)wcstol(s.substr(0, x).c_str(), nullptr, 10);
    h = (int)wcstol(s.substr(x + 1).c_str(), nullptr, 10);
    return w > 300 && h > 300;
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE hPrev, LPWSTR lpCmdLine, int nCmdShow) {
    (void)hPrev; (void)lpCmdLine; (void)nCmdShow;
    HANDLE mutex = CreateMutexW(nullptr, TRUE, L"WorkLogNativeWin32_SingleInstance");
    if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        MessageBoxW(nullptr, L"البرنامج مفتوح بالفعل.", L"سجل الأعمال اليومية", MB_OK | MB_ICONINFORMATION);
        return 0;
    }

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    wstring shotFolder;
    wstring windowShotPath;
    wstring dateArg;
    wstring uiTestPath;
    wstring dialogShotFolder;
    wstring formShotFolder;
    wstring reportDemoFolder;
    wstring screenArg;
    wstring sizeArg;
    wstring textModeArg;
    wstring shotSizeArg;
    wstring xlsxTestPath;
    bool shotMode = false;
    for (int i = 1; i < argc; i++) {
        if (lstrcmpiW(argv[i], L"--screenshots") == 0 && i + 1 < argc) {
            shotMode = true;
            shotFolder = argv[i + 1];
            i++;
        } else if (lstrcmpiW(argv[i], L"--windowshot") == 0 && i + 1 < argc) {
            windowShotPath = argv[i + 1];
            i++;
        } else if (lstrcmpiW(argv[i], L"--date") == 0 && i + 1 < argc) {
            dateArg = argv[i + 1];
            i++;
        } else if (lstrcmpiW(argv[i], L"--uitest") == 0 && i + 1 < argc) {
            uiTestPath = argv[i + 1];
            i++;
        } else if (lstrcmpiW(argv[i], L"--dialogshots") == 0 && i + 1 < argc) {
            dialogShotFolder = argv[i + 1];
            i++;
        } else if (lstrcmpiW(argv[i], L"--formshot") == 0 && i + 1 < argc) {
            formShotFolder = argv[i + 1];
            i++;
        } else if (lstrcmpiW(argv[i], L"--reportdemo") == 0 && i + 1 < argc) {
            reportDemoFolder = argv[i + 1];
            i++;
        } else if (lstrcmpiW(argv[i], L"--screen") == 0 && i + 1 < argc) {
            screenArg = argv[i + 1];
            i++;
        } else if (lstrcmpiW(argv[i], L"--size") == 0 && i + 1 < argc) {
            sizeArg = argv[i + 1];
            i++;
        } else if (lstrcmpiW(argv[i], L"--textmode") == 0 && i + 1 < argc) {
            textModeArg = argv[i + 1];
            i++;
        } else if (lstrcmpiW(argv[i], L"--shotsize") == 0 && i + 1 < argc) {
            shotSizeArg = argv[i + 1];
            i++;
        } else if (lstrcmpiW(argv[i], L"--xlsxtest") == 0 && i + 1 < argc) {
            xlsxTestPath = argv[i + 1];
            i++;
        }
    }
    if (!xlsxTestPath.empty()) {
        // a headless export of text full of XML trouble: & < > " ' / \ and a
        // newline, plus a control character the writer must drop. CI parses the
        // result with a real XML parser.
        biz::ReportDoc doc;
        doc.title = L"تقرير الأعمال اليومي";
        doc.subtitle = L"محطة أبوقير الجديدة · إدارة GIS";
        biz::ReportWork w;
        w.number = L"WO-0001";
        w.date = L"2026-12-24";
        w.equipment = L"S&T <المحول> \"الرئيسي\"";
        w.type = L"وقائي";
        w.status = L"متوقف";
        w.shift = L"صباحية A";
        w.executors = L"أحمد سامي عبد الله، كريم فؤاد محمود";
        w.hours = L"3.5";
        w.description = L"تأكيد توريد من شركة S&T عبر بوابة 21/24 \"خطة الصيانة\" "
                        L"<PM-2026/12> و'علامة اقتباس' وشرطة عكسية \\ ثم ";
        w.description += wstring(1, (wchar_t)0x01);
        w.description += L" سطر جديد:\nالسطر الثاني — أرقام 123 ونهاية";
        w.stopReason = L"انتظار قطعة <الغيار> بنسبة 100%";
        doc.works.push_back(w);
        wstring err;
        if (!WriteXlsxReport(xlsxTestPath, doc, L"", L"2026-12-24", L"2026-12-24", err)) {
            return 1;
        }
        return 0;
    }
    if (!textModeArg.empty()) ui::SetTextMode(_wtoi(textModeArg.c_str()));
    if (!shotSizeArg.empty()) {
        size_t x = shotSizeArg.find(L'x');
        if (x != wstring::npos)
            ui::SetShotSize(_wtoi(shotSizeArg.substr(0, x).c_str()),
                            _wtoi(shotSizeArg.substr(x + 1).c_str()));
    }

    ApplyTheme(WL_THEME_DEFAULT);

    App& a = A();
    wstring folder = ExeFolder();
    wstring dataFolder = JoinPath(folder, L"data");
    if (!uiTestPath.empty()) {
        // the self test gets a throw-away database so it never touches real data
        wchar_t tmp[MAX_PATH];
        tmp[0] = 0;
        GetTempPathW(MAX_PATH, tmp);
        dataFolder = JoinPath(wstring(tmp), L"wl_uitest_" + NewId());
    }
    if (!EnsureFolder(dataFolder)) {
        MessageBoxW(nullptr, L"تعذر إنشاء مجلد البيانات data بجوار البرنامج.\nتأكد أن المجلد قابل للكتابة.",
                    L"سجل الأعمال اليومية", MB_OK | MB_ICONERROR);
        return 1;
    }
    a.dbPath = JoinPath(dataFolder, L"worklog.db");
    wstring err;
    wstring openNotice;
    if (!a.db.Open(a.dbPath, err, openNotice)) {
        MessageBoxW(nullptr, (L"تعذر فتح قاعدة البيانات:\n" + err).c_str(),
                    L"سجل الأعمال اليومية", MB_OK | MB_ICONERROR);
        return 1;
    }

    if (!Start(hInst, dataFolder, !shotMode)) {
        MessageBoxW(nullptr, L"تعذر بدء الواجهة.", L"سجل الأعمال اليومية", MB_OK | MB_ICONERROR);
        return 1;
    }

    if (!openNotice.empty() && !shotMode && windowShotPath.empty() && formShotFolder.empty()) {
        MessageBoxW(a.hwnd, openNotice.c_str(), L"سجل الأعمال اليومية", MB_OK | MB_ICONINFORMATION);
    }

    LoadAllLists();
    if (!dateArg.empty() && IsIsoDate(dateArg)) {
        a.homeDate = dateArg;
        a.repDate = dateArg;
        Navigate(SC_HOME);
        LoadHome();
        LayoutScreen(SC_HOME);
        InvalidateRect(a.hwnd, nullptr, FALSE);
    }

    int rc = 0;
    if (!dialogShotFolder.empty()) {
        EnsureFolder(dialogShotFolder);
        SeedDemoData();
        a.homeDate = TodayIso();
        Navigate(SC_HOME);
        LoadHome();
        // 1) «لا يوجد أعمال»
        a.dialogShot = JoinPath(dialogShotFolder, L"dialog-none.png");
        ActMarkDayNoWork();
        // 2) إضافة معدة (ثمانية حقول)
        a.dialogShot = JoinPath(dialogShotFolder, L"dialog-equipment.png");
        ActEquipmentAdd();
        // 3) صندوق إدخال نص
        a.dialogShot = JoinPath(dialogShotFolder, L"dialog-input.png");
        wstring name = L"منفذ جديد";
        ShowInputBox(a.hwnd, L"اسم المنفذ", name);
        // 4) منتقي التاريخ
        a.dialogShot = JoinPath(dialogShotFolder, L"dialog-date.png");
        wstring iso;
        ShowDatePicker(a.hwnd, TodayIso(), iso);
        // 5) كارت تفاصيل العمل
        a.logFrom = L"2026-01-01";
        a.logTo = TodayIso();
        LoadLog();
        if (!a.logRows.empty()) {
            a.dialogShot = JoinPath(dialogShotFolder, L"dialog-details.png");
            bool edit = false, del = false;
            ShowOrderDetails(a.hwnd, a.logRows[0], edit, del);
        }
        a.dialogShot.clear();
    } else if (!uiTestPath.empty()) {
        wstring report;
        rc = RunUiSelfTests(uiTestPath, report);
        HANDLE h = CreateFileW(uiTestPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                               FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h != INVALID_HANDLE_VALUE) {
            std::string utf = WToUtf8(report);
            DWORD written = 0;
            WriteFile(h, utf.data(), (DWORD)utf.size(), &written, nullptr);
            CloseHandle(h);
        }
    } else if (!reportDemoFolder.empty()) {
        // a printed report with a very long description: proof that nothing is cut
        EnsureFolder(reportDemoFolder);
        SeedDemoData();
        a.homeDate = IsIsoDate(dateArg) ? dateArg : TodayIso();
        {
            biz::OrderInput in;
            in.date = a.homeDate;
            in.shift = a.shifts.empty() ? wstring(L"صباحية A") : a.shifts[0];
            in.status = kStatusStopped;
            in.workType = kTypePreventive;
            if (!a.equipment.empty()) in.equipmentId = a.equipment[0].id;
            // a realistic long description, not one sentence repeated
            wstring longDesc =
                L"تم فحص المحول الرئيسي للوحدة 6 وقياس مقاومة العزل للأطوار الثلاثة، وجاءت "
                L"القراءات مطابقة للحدود المسموح بها. تم تنظيف العوازل من الأتربة والزيوت المتراكمة "
                L"وشد أطراف الكابلات ومراجعة نظام التبريد والمرواح، وضبط أجهزة الوقاية والتأكد من "
                L"عملها عند الاختبار. راجعنا مستوى الزيت في المحول ودرجة حرارته أثناء التشغيل، "
                L"وسجلنا قراءات العدادات في سجل المعدة. وجدنا تسريبًا بسيطًا في وصلة الأرضي وتم "
                L"إحكامه، وتم تغيير فلتر الهواء. العمل استمر من الثامنة صباحًا حتى الواحدة بعد "
                L"الظهر بمساعدة الوردية السابقة، وتم تسليم الموقع بعد التأكد من نظافة منطقة العمل "
                L"وسلامة الأقفال. (نهاية الوصف الطويل)";
            in.description = longDesc;
            in.stopReason = L"توقف العمل مؤقتًا لعدم توفر قطعة الغيار المطلوبة، وتم إبلاغ الوردية "
                            L"التالية لمتابعة الاستكمال بعد وصول القطعة وتأكيد المخزن موعد التوريد.";
            in.hours = 3.5;
            wstring err, msg;
            biz::SaveOrder(a.db, in, err, msg);
        }
        biz::ReportDoc doc;
        wstring err;
        if (biz::BuildDayWorkReport(a.db, a.homeDate, doc, err)) {
            // the same report as a PDF, so the print button can be checked end to end
            wstring pdfPath = JoinPath(reportDemoFolder, L"report-demo.pdf");
            wstring pdfErr;
            bool pdfOk = WriteReportPdf(pdfPath, doc, pdfErr);
            {
                wstring note = pdfOk ? wstring(L"ok") : (L"FAILED: " + pdfErr);
                HANDLE lf = CreateFileW(JoinPath(reportDemoFolder, L"report-demo-pdf.txt").c_str(),
                                        GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                        FILE_ATTRIBUTE_NORMAL, nullptr);
                if (lf != INVALID_HANDLE_VALUE) {
                    std::string u = WToUtf8(note);
                    DWORD w = 0;
                    WriteFile(lf, u.data(), (DWORD)u.size(), &w, nullptr);
                    CloseHandle(lf);
                }
            }
            // the same day as an Excel file, to check the sheet end to end
            {
                wstring xErr;
                WriteXlsxReport(JoinPath(reportDemoFolder, L"report-demo.xlsx"), doc,
                                DateWithDay(a.homeDate), a.homeDate, a.homeDate, xErr);
            }
            wstring html = biz::BuildWorkReportHtml(doc);
            std::string utf = WToUtf8(html);
            wstring path = JoinPath(reportDemoFolder, L"report-demo.html");
            HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                   FILE_ATTRIBUTE_NORMAL, nullptr);
            if (h != INVALID_HANDLE_VALUE) {
                DWORD written = 0;
                WriteFile(h, utf.data(), (DWORD)utf.size(), &written, nullptr);
                CloseHandle(h);
            }
        }
    } else if (!formShotFolder.empty()) {
        // proof shot for the date rule: the work form takes the day on the day sheet,
        // while the «تسجيل عمل» tab starts a new work on today
        EnsureFolder(formShotFolder);
        SeedDemoData();
        a.homeDate = IsIsoDate(dateArg) ? dateArg : wstring(L"2026-12-20");
        Navigate(SC_HOME);
        LoadHome();
        LayoutScreen(SC_HOME);
        ActNewOrder();                 // what the day sheet button does
        DWORD until = GetTickCount() + 600;
        MSG m;
        while (GetTickCount() < until) {
            while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
            Sleep(20);
        }
        CaptureWindow(JoinPath(formShotFolder, L"form-from-sheet.png"));
        Navigate(SC_HOME);
        LoadHome();
        Navigate(SC_NEW);              // the tab, opened by hand
        until = GetTickCount() + 600;
        while (GetTickCount() < until) {
            while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
            Sleep(20);
        }
        CaptureWindow(JoinPath(formShotFolder, L"form-from-tab.png"));
    } else if (!windowShotPath.empty()) {
        if (!sizeArg.empty() && a.hwnd) {
            int w = 0, h = 0;
            if (ScreenSizeFromArg(sizeArg, w, h)) {
                ShowWindow(a.hwnd, SW_RESTORE);
                RECT r = { 0, 0, w, h };
                AdjustWindowRectEx(&r, WS_OVERLAPPEDWINDOW, FALSE, 0);
                SetWindowPos(a.hwnd, nullptr, 0, 0, r.right - r.left, r.bottom - r.top,
                             SWP_NOZORDER | SWP_NOACTIVATE);
            }
        }
        if (!screenArg.empty()) {
            SeedDemoData();
            a.homeDate = IsIsoDate(dateArg) ? dateArg : TodayIso();
            a.repDate = a.homeDate;
            Navigate(ScreenFromArg(screenArg));
        }
        DWORD until = GetTickCount() + 700;
        MSG m;
        while (GetTickCount() < until) {
            while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
            Sleep(20);
        }
        CaptureWindow(windowShotPath);
    } else if (shotMode) {
        RunScreenshots(shotFolder);
    } else {
        rc = RunMessageLoop();
    }
    Shutdown();
    if (mutex) CloseHandle(mutex);
    return rc;
}
