#include "business.h"
#include <cstdlib>

namespace {

wstring HtmlEscape(const wstring& s) {
    wstring o;
    for (size_t i = 0; i < s.size(); i++) {
        wchar_t c = s[i];
        if (c == L'&') o += L"&amp;";
        else if (c == L'<') o += L"&lt;";
        else if (c == L'>') o += L"&gt;";
        else if (c == L'"') o += L"&quot;";
        else o += c;
    }
    return o;
}

bool WriteUtf8File(const wstring& path, const std::string& bytes, wstring& err) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        err = Fmt(L"تعذر إنشاء الملف: %s", path.c_str());
        return false;
    }
    DWORD written = 0;
    BOOL ok = WriteFile(h, bytes.data(), (DWORD)bytes.size(), &written, nullptr);
    CloseHandle(h);
    if (!ok || written != bytes.size()) {
        err = Fmt(L"تعذر الكتابة في الملف: %s", path.c_str());
        return false;
    }
    return true;
}

std::string WithBom(const std::string& s) {
    std::string out;
    out.push_back((char)0xEF); out.push_back((char)0xBB); out.push_back((char)0xBF);
    out += s;
    return out;
}

}  // namespace

bool biz::BuildDailyReport(Db& db, const wstring& date, ReportData& out, wstring& err) {
    out = ReportData();
    out.title = L"تقرير الأعمال اليومي";
    out.subtitle = Fmt(L"%s — محطة أبوقير الجديدة · إدارة GIS", DateWithDay(date).c_str());
    out.headers.push_back(L"رقم العمل");
    out.headers.push_back(L"المعدة");
    out.headers.push_back(L"نوع العمل");
    out.headers.push_back(L"الحالة");
    out.headers.push_back(L"الوردية");
    out.headers.push_back(L"المنفذين");
    out.headers.push_back(L"المدة");
    out.headers.push_back(L"الوصف / سبب التوقف");

    vector<WorkOrder> orders;
    if (!db.LoadOrders(date, date, L"", L"", L"", L"", L"", false, orders, err)) return false;

    DayNote note;
    if (!db.GetDayNote(date, note, err)) return false;
    if (orders.empty() && note.exists) {
        ReportRow r;
        r.cells.push_back(L"—");
        r.cells.push_back(L"—");
        r.cells.push_back(L"—");
        r.cells.push_back(note.kind);
        r.cells.push_back(L"—");
        r.cells.push_back(L"—");
        r.cells.push_back(L"0.00");
        r.cells.push_back(note.kind == kDayEmergency ? L"يوم طوارئ — لا يوجد أعمال مسجلة"
                                                     : L"يوم عطلة — لا يوجد أعمال مسجلة");
        out.rows.push_back(r);
        out.footer = Fmt(L"اليوم متسجل كـ«%s» — عدد الأعمال: 0", note.kind.c_str());
        return true;
    }

    double totalHours = 0;
    for (size_t i = 0; i < orders.size(); i++) {
        WorkOrder& o = orders[i];
        vector<wstring> ids, names;
        if (!db.OrderExecutors(o.id, ids, names, err)) return false;
        wstring who;
        for (size_t k = 0; k < names.size(); k++) {
            if (k) who += L"، ";
            who += names[k];
        }
        wstring text = o.description;
        if (o.status == kStatusStopped && !o.stopReason.empty()) {
            if (!text.empty()) text += L" — ";
            text += L"سبب التوقف: " + o.stopReason;
        }
        ReportRow r;
        r.cells.push_back(o.number);
        r.cells.push_back(o.equipmentName);
        r.cells.push_back(o.workType);
        r.cells.push_back(o.status);
        r.cells.push_back(o.shift);
        r.cells.push_back(who);
        r.cells.push_back(FormatNum(o.hours, 2));
        r.cells.push_back(text);
        out.rows.push_back(r);
        totalHours += o.hours;
    }
    if (out.rows.empty()) {
        out.footer = L"لا يوجد أعمال مسجلة في هذا اليوم.";
    } else {
        out.footer = Fmt(L"عدد الأعمال: %d — إجمالي الساعات: %s",
                         (int)out.rows.size(), FormatNum(totalHours, 2).c_str());
    }
    return true;
}

bool biz::ExportCsv(const wstring& path, const ReportData& data, wstring& err) {
    std::string s;
    // Excel splits columns by the list separator of the Windows language; this
    // first line tells it to use the comma no matter the locale
    s += "sep=,\r\n";
    s += WToUtf8(data.title) + "\r\n";
    for (size_t i = 0; i < data.headers.size(); i++) {
        if (i) s += ",";
        s += "\"" + WToUtf8(data.headers[i]) + "\"";
    }
    s += "\r\n";
    for (size_t r = 0; r < data.rows.size(); r++) {
        for (size_t c = 0; c < data.rows[r].cells.size(); c++) {
            if (c) s += ",";
            wstring v = data.rows[r].cells[c];
            std::string u = WToUtf8(v);
            std::string quoted;
            for (size_t k = 0; k < u.size(); k++) {
                if (u[k] == '"') quoted += "\"\"";
                else quoted += u[k];
            }
            s += "\"" + quoted + "\"";
        }
        s += "\r\n";
    }
    if (!data.footer.empty()) s += "\"" + WToUtf8(data.footer) + "\"\r\n";
    return WriteUtf8File(path, WithBom(s), err);
}

wstring biz::BuildReportHtml(const ReportData& data) {
    wstring h;
    h += L"<!DOCTYPE html><html dir=\"rtl\" lang=\"ar\"><head><meta charset=\"utf-8\">";
    h += L"<title>" + HtmlEscape(data.title) + L" — " + HtmlEscape(data.subtitle) + L"</title><style>";
    h += L"body{font-family:Tahoma,Arial,sans-serif;background:#F3F6F8;color:#1F2A33;margin:0;padding:24px;}";
    h += L".sheet{background:#fff;border-radius:12px;padding:24px;max-width:1000px;margin:0 auto;";
    h += L"box-shadow:0 1px 4px rgba(0,0,0,.08);}";
    h += L"h1{font-size:20px;margin:0 0 4px;} .sub{color:#5B6B7A;font-size:13px;margin-bottom:16px;}";
    h += L"table{width:100%;border-collapse:collapse;font-size:13px;}";
    h += L"th{background:#F3F6F8;color:#3C4A57;text-align:right;padding:9px 10px;border-bottom:2px solid #DCE4EA;}";
    h += L"td{padding:8px 10px;border-bottom:1px solid #EEF2F5;}";
    h += L".foot{margin-top:14px;color:#5B6B7A;font-size:12px;}";
    h += L".bar{margin:0 auto 14px;max-width:1000px;text-align:left;}";
    h += L"button{background:#1B6FA8;color:#fff;border:0;border-radius:8px;padding:10px 18px;font:inherit;cursor:pointer;}";
    h += L"@media print{body{background:#fff;padding:0}.bar{display:none}.sheet{box-shadow:none;border-radius:0}}";
    h += L"</style></head><body>";
    h += L"<div class=\"bar\"><button onclick=\"window.print()\">طباعة / حفظ PDF</button></div>";
    // printing starts on its own; the button above stays as a fallback
    h += L"<script>window.addEventListener('load',function(){setTimeout(function(){window.print();},400);});</script>";
    h += L"<div class=\"sheet\"><h1>" + HtmlEscape(data.title) + L"</h1>";
    h += L"<div class=\"sub\">" + HtmlEscape(data.subtitle) + L"</div>";
    h += L"<table><thead><tr>";
    for (size_t i = 0; i < data.headers.size(); i++) h += L"<th>" + HtmlEscape(data.headers[i]) + L"</th>";
    h += L"</tr></thead><tbody>";
    for (size_t r = 0; r < data.rows.size(); r++) {
        h += L"<tr>";
        for (size_t c = 0; c < data.rows[r].cells.size(); c++) {
            h += L"<td>" + HtmlEscape(data.rows[r].cells[c]) + L"</td>";
        }
        h += L"</tr>";
    }
    if (data.rows.empty()) {
        h += L"<tr><td colspan=\"9\" style=\"text-align:center;color:#8895A2\">لا توجد بيانات في الفترة المحددة</td></tr>";
    }
    h += L"</tbody></table>";
    if (!data.footer.empty()) h += L"<div class=\"foot\">" + HtmlEscape(data.footer) + L"</div>";
    h += L"</div></body></html>";
    return h;
}

bool biz::OpenInBrowser(const wstring& htmlPath, wstring& err) {
    HINSTANCE r = ShellExecuteW(nullptr, L"open", htmlPath.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    if ((INT_PTR)r <= 32) {
        err = L"تعذر فتح المتصفح لعرض التقرير.";
        return false;
    }
    return true;
}
