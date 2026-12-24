// A real .xlsx export: one RTL sheet, styled header, frozen header row, real
// date and number cells. Written by hand: a stored (uncompressed) zip plus the
// four XML parts Excel needs.
#include "ui.h"
#include <string>
#include <vector>

namespace ui {
namespace {

unsigned Crc32(const unsigned char* d, size_t n) {
    static unsigned table[256];
    static bool ready = false;
    if (!ready) {
        for (unsigned i = 0; i < 256; i++) {
            unsigned c = i;
            for (int k = 0; k < 8; k++) c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            table[i] = c;
        }
        ready = true;
    }
    unsigned crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; i++) crc = table[(crc ^ d[i]) & 0xFF] ^ (crc >> 8);
    return crc ^ 0xFFFFFFFFu;
}

void Put16(std::string& s, unsigned v) {
    s += (char)(v & 0xFF);
    s += (char)((v >> 8) & 0xFF);
}
void Put32(std::string& s, unsigned v) {
    s += (char)(v & 0xFF);
    s += (char)((v >> 8) & 0xFF);
    s += (char)((v >> 16) & 0xFF);
    s += (char)((v >> 24) & 0xFF);
}

struct ZipEntry {
    std::string name;
    std::string data;
    unsigned crc;
    unsigned offset;
};

struct Zip {
    std::string out;
    std::vector<ZipEntry> entries;
    void Add(const std::string& name, const std::string& data) {
        ZipEntry e;
        e.name = name;
        e.data = data;
        e.crc = Crc32((const unsigned char*)data.data(), data.size());
        e.offset = (unsigned)out.size();
        Put32(out, 0x04034b50);
        Put16(out, 20);
        Put16(out, 0x0800);          // UTF-8 names
        Put16(out, 0);               // stored
        Put16(out, 0);               // time
        Put16(out, 0x21);            // date 1980-01-01
        Put32(out, e.crc);
        Put32(out, (unsigned)data.size());
        Put32(out, (unsigned)data.size());
        Put16(out, (unsigned)name.size());
        Put16(out, 0);
        out += name;
        out += data;
        entries.push_back(e);
    }
    void Finish() {
        unsigned cdStart = (unsigned)out.size();
        for (size_t i = 0; i < entries.size(); i++) {
            const ZipEntry& e = entries[i];
            Put32(out, 0x02014b50);
            Put16(out, 20);
            Put16(out, 20);
            Put16(out, 0x0800);
            Put16(out, 0);
            Put16(out, 0);
            Put16(out, 0x21);
            Put32(out, e.crc);
            Put32(out, (unsigned)e.data.size());
            Put32(out, (unsigned)e.data.size());
            Put16(out, (unsigned)e.name.size());
            Put16(out, 0);
            Put16(out, 0);
            Put16(out, 0);
            Put16(out, 0);
            Put32(out, 0);
            Put32(out, e.offset);
            out += e.name;
        }
        unsigned cdSize = (unsigned)out.size() - cdStart;
        Put32(out, 0x06054b50);
        Put16(out, 0);
        Put16(out, 0);
        Put16(out, (unsigned)entries.size());
        Put16(out, (unsigned)entries.size());
        Put32(out, cdSize);
        Put32(out, cdStart);
        Put16(out, 0);
    }
};

// Text goes into the XML as UTF-8 with every character XML 1.0 allows and
// nothing else: & < > " ' are escaped, tab/newline/return stay (they are legal),
// and every other control character is dropped. Excel refuses the whole sheet
// otherwise, with a «repair» prompt instead of the report.
std::string Xml(const wstring& s) {
    std::string u = WToUtf8(s);
    std::string o;
    for (size_t i = 0; i < u.size(); i++) {
        unsigned char c = (unsigned char)u[i];
        if (c == '&') o += "&amp;";
        else if (c == '<') o += "&lt;";
        else if (c == '>') o += "&gt;";
        else if (c == '"') o += "&quot;";
        else if (c == '\'') o += "&apos;";
        else if (c == '\t' || c == '\n' || c == '\r') o += (char)c;
        else if (c < 0x20) o += ' ';
        else o += (char)c;
    }
    // U+FFFE and U+FFFF are not XML characters either
    std::string clean;
    for (size_t i = 0; i < o.size();) {
        if (i + 2 < o.size() && (unsigned char)o[i] == 0xEF &&
            (unsigned char)o[i + 1] == 0xBF &&
            ((unsigned char)o[i + 2] == 0xBE || (unsigned char)o[i + 2] == 0xBF)) {
            i += 3;
            continue;
        }
        clean += o[i];
        i++;
    }
    return clean;
}

std::string ColName(int c) {           // 1 -> A
    std::string s;
    while (c > 0) {
        int m = (c - 1) % 26;
        s = (char)('A' + m) + s;
        c = (c - 1) / 26;
    }
    return s;
}

std::string CellRef(int col, int row) {
    char b[16];
    sprintf_s(b, sizeof(b), "%s%d", ColName(col).c_str(), row);
    return b;
}

// 1899-12-30 based serial for an ISO date
double DateSerial(const wstring& iso) {
    int y = _wtoi(iso.substr(0, 4).c_str());
    int m = _wtoi(iso.substr(5, 2).c_str());
    int d = _wtoi(iso.substr(8, 2).c_str());
    if (m <= 2) { y -= 1; m += 12; }
    int a = y / 100;
    int b = 2 - a + a / 4;
    long jd = (long)(365.25 * (y + 4716)) + (long)(30.6001 * (m + 1)) + d + b - 1524;
    return (double)(jd - 2415021) + 0.0;   // days since 1899-12-30
}

std::string StrCell(int col, int row, const wstring& text, int style) {
    std::string r = "<c r=\"" + CellRef(col, row) + "\" s=\"" + std::to_string(style) +
                    "\" t=\"inlineStr\"><is><t xml:space=\"preserve\">" + Xml(text) +
                    "</t></is></c>";
    return r;
}

std::string NumCell(int col, int row, double v, int style) {
    char b[64];
    sprintf_s(b, sizeof(b), "%.4f", v);
    std::string s(b);
    while (s.size() > 1 && s[s.size() - 1] == '0') s.erase(s.size() - 1);
    if (!s.empty() && s[s.size() - 1] == '.') s.erase(s.size() - 1);
    return "<c r=\"" + CellRef(col, row) + "\" s=\"" + std::to_string(style) + "\"><v>" + s +
           "</v></c>";
}

std::string DateCell(int col, int row, const wstring& iso, int style) {
    char b[64];
    sprintf_s(b, sizeof(b), "%.0f", DateSerial(iso));
    return "<c r=\"" + CellRef(col, row) + "\" s=\"" + std::to_string(style) + "\"><v>" + b +
           "</v></c>";
}

// How wide a text is in Excel column units (one unit is the width of «0» in the
// cell font). Arabic letters in Tahoma are narrower than digits, so they count
// 0.9; a space counts 0.6; everything else 1.0. Used to size a column to the
// widest cell in it instead of guessing a fixed width.
double TextUnits(const wstring& text) {
    std::string u = WToUtf8(text);
    double n = 0;
    for (size_t i = 0; i < u.size();) {
        unsigned char c = (unsigned char)u[i];
        unsigned cp = c;
        size_t len = 1;
        if (c >= 0xF0) { cp = c & 0x07; len = 4; }
        else if (c >= 0xE0) { cp = c & 0x0F; len = 3; }
        else if (c >= 0xC0) { cp = c & 0x1F; len = 2; }
        for (size_t k = 1; k < len && i + k < u.size(); k++)
            cp = (cp << 6) | ((unsigned char)u[i + k] & 0x3F);
        i += len;
        if (cp == 0x20) n += 0.6;
        else if (cp >= 0x0600) n += 0.9;
        else n += 1.0;
    }
    return n;
}

double MaxD(double a, double b) { return a > b ? a : b; }

const char* kStyles =
    "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
    "<styleSheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\">"
    "<numFmts count=\"2\"><numFmt numFmtId=\"164\" formatCode=\"yyyy-mm-dd\"/>"
    "<numFmt numFmtId=\"165\" formatCode=\"0.00\"/></numFmts>"
    "<fonts count=\"5\">"
    "<font><sz val=\"11\"/><name val=\"Tahoma\"/></font>"
    "<font><b/><sz val=\"14\"/><color rgb=\"FFFFFFFF\"/><name val=\"Tahoma\"/></font>"
    "<font><sz val=\"10\"/><color rgb=\"FF5B6B7A\"/><name val=\"Tahoma\"/></font>"
    "<font><b/><sz val=\"11\"/><color rgb=\"FFFFFFFF\"/><name val=\"Tahoma\"/></font>"
    "<font><b/><sz val=\"11\"/><color rgb=\"FF1F2A33\"/><name val=\"Tahoma\"/></font>"
    "</fonts>"
    "<fills count=\"5\">"
    "<fill><patternFill patternType=\"none\"/></fill>"
    "<fill><patternFill patternType=\"gray125\"/></fill>"
    "<fill><patternFill patternType=\"solid\"><fgColor rgb=\"FF17233A\"/></patternFill></fill>"
    "<fill><patternFill patternType=\"solid\"><fgColor rgb=\"FF1B6FA8\"/></patternFill></fill>"
    "<fill><patternFill patternType=\"solid\"><fgColor rgb=\"FFF3F6F8\"/></patternFill></fill>"
    "</fills>"
    "<borders count=\"2\"><border><left/><right/><top/><bottom/><diagonal/></border>"
    "<border><left style=\"thin\"><color rgb=\"FFDCE4EA\"/></left>"
    "<right style=\"thin\"><color rgb=\"FFDCE4EA\"/></right>"
    "<top style=\"thin\"><color rgb=\"FFDCE4EA\"/></top>"
    "<bottom style=\"thin\"><color rgb=\"FFDCE4EA\"/></bottom><diagonal/></border></borders>"
    "<cellStyleXfs count=\"1\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\"/></cellStyleXfs>"
    "<cellXfs count=\"9\">"
    "<xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\"/>"
    "<xf numFmtId=\"0\" fontId=\"1\" fillId=\"2\" borderId=\"0\" xfId=\"0\" applyFont=\"1\" applyFill=\"1\" applyAlignment=\"1\"><alignment horizontal=\"center\" vertical=\"center\" readingOrder=\"2\"/></xf>"
    "<xf numFmtId=\"0\" fontId=\"2\" fillId=\"0\" borderId=\"0\" xfId=\"0\" applyFont=\"1\" applyAlignment=\"1\"><alignment horizontal=\"right\" readingOrder=\"2\"/></xf>"
    "<xf numFmtId=\"0\" fontId=\"3\" fillId=\"3\" borderId=\"1\" xfId=\"0\" applyFont=\"1\" applyFill=\"1\" applyBorder=\"1\" applyAlignment=\"1\"><alignment horizontal=\"center\" vertical=\"center\" wrapText=\"1\" readingOrder=\"2\"/></xf>"
    "<xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"1\" xfId=\"0\" applyBorder=\"1\" applyAlignment=\"1\"><alignment horizontal=\"right\" vertical=\"top\" wrapText=\"1\" readingOrder=\"2\"/></xf>"
    "<xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"1\" xfId=\"0\" applyBorder=\"1\" applyAlignment=\"1\"><alignment horizontal=\"right\" vertical=\"top\" wrapText=\"1\" readingOrder=\"2\"/></xf>"
    "<xf numFmtId=\"165\" fontId=\"0\" fillId=\"0\" borderId=\"1\" xfId=\"0\" applyNumberFormat=\"1\" applyBorder=\"1\" applyAlignment=\"1\"><alignment horizontal=\"center\" vertical=\"top\" readingOrder=\"2\"/></xf>"
    "<xf numFmtId=\"164\" fontId=\"0\" fillId=\"0\" borderId=\"1\" xfId=\"0\" applyNumberFormat=\"1\" applyBorder=\"1\" applyAlignment=\"1\"><alignment horizontal=\"center\" vertical=\"top\" readingOrder=\"2\"/></xf>"
    "<xf numFmtId=\"0\" fontId=\"4\" fillId=\"4\" borderId=\"1\" xfId=\"0\" applyFont=\"1\" applyFill=\"1\" applyBorder=\"1\" applyAlignment=\"1\"><alignment horizontal=\"right\" readingOrder=\"2\"/></xf>"
    "</cellXfs>"
    "<cellStyles count=\"1\"><cellStyle name=\"Normal\" xfId=\"0\" builtinId=\"0\"/></cellStyles>"
    "</styleSheet>";

}  // namespace

bool WriteXlsxReport(const wstring& path, const biz::ReportDoc& doc, const wstring& periodLabel,
                     const wstring& fromIso, const wstring& toIso, wstring& err) {
    (void)periodLabel;
    std::string rows;

    const wchar_t* head[8] = { L"رقم العمل", L"المعدة", L"نوع العمل", L"الحالة",
                               L"الوردية", L"المنفذين", L"المدة",
                               L"الوصف / سبب التوقف" };

    // ---- column widths fitted to the content ------------------------------
    // Excel keeps whatever width it is handed, so the fixed widths (10 for the
    // duration, 60 for the description) left short columns looking empty and
    // long text cut. Measure every cell instead: a column gets its widest cell
    // plus padding, with a floor so a short column stays usable and a cap so the
    // description wraps instead of pushing the sheet off the screen.
    double need[9];
    for (int c = 1; c <= 8; c++) need[c] = TextUnits(head[c - 1]);
    need[1] = MaxD(need[1], TextUnits(L"الفترة"));
    need[1] = MaxD(need[1], TextUnits(L"الإجمالي"));
    need[7] = MaxD(need[7], 6.0);                 // the 0.00 number format
    for (size_t i = 0; i < doc.works.size(); i++) {
        const biz::ReportWork& w = doc.works[i];
        wstring desc = w.description;
        if (!w.stopReason.empty())
            desc += (desc.empty() ? L"" : L" — ") + wstring(L"سبب التوقف: ") + w.stopReason;
        double d[9] = { 0, TextUnits(w.number), TextUnits(w.equipment), TextUnits(w.type),
                        TextUnits(w.status), TextUnits(w.shift), TextUnits(w.executors),
                        TextUnits(w.hours), TextUnits(desc) };
        for (int c = 1; c <= 8; c++) need[c] = MaxD(need[c], d[c]);
    }
    need[8] = MaxD(need[8], TextUnits(Fmt(L"عدد الأعمال: %d", (int)doc.works.size())));
    int colW[9];
    for (int c = 1; c <= 8; c++) {
        double v = need[c] + 2.5;
        double lo = 9.0, hi = (c == 8) ? 58.0 : 42.0;
        if (v < lo) v = lo;
        if (v > hi) v = hi;
        colW[c] = (int)(v + 0.5);
    }

    // row 1: title across the eight columns
    rows += "<row r=\"1\" ht=\"26\" customHeight=\"1\">" + StrCell(1, 1, doc.title, 1);
    for (int c = 2; c <= 8; c++) rows += "<c r=\"" + CellRef(c, 1) + "\" s=\"1\"/>";
    rows += "</row>";

    // row 2: the period, with real date cells
    rows += "<row r=\"2\" ht=\"18\" customHeight=\"1\">";
    rows += StrCell(1, 2, L"الفترة", 2);
    rows += DateCell(2, 2, fromIso, 7);
    if (toIso != fromIso) {
        rows += StrCell(3, 2, L"إلى", 2);
        rows += DateCell(4, 2, toIso, 7);
    }
    if (!doc.subtitle.empty()) rows += StrCell(6, 2, doc.subtitle, 2);
    rows += "</row>";

    // row 3: the header
    rows += "<row r=\"3\" ht=\"30\" customHeight=\"1\">";
    for (int c = 1; c <= 8; c++) rows += StrCell(c, 3, head[c - 1], 3);
    rows += "</row>";

    int r = 4;
    double total = 0;
    for (size_t i = 0; i < doc.works.size(); i++) {
        const biz::ReportWork& w = doc.works[i];
        wstring desc = w.description;
        if (!w.stopReason.empty())
            desc += (desc.empty() ? L"" : L" — ") + wstring(L"سبب التوقف: ") + w.stopReason;
        // Every body cell wraps, so the row must be as tall as the tallest cell
        // needs at that column's fitted width: count the lines each cell wraps to
        // and take the largest. One line is 15 points, plus 6 for the padding.
        const wstring* cells[8] = { &w.number, &w.equipment, &w.type, &w.status, &w.shift,
                                    &w.executors, &w.hours, &desc };
        int lines = 1;
        for (int c = 1; c <= 8; c++) {
            double avail = (double)colW[c] - 1.5;
            if (avail < 1.0) avail = 1.0;
            int n = (int)(TextUnits(*cells[c - 1]) / avail + 0.999);
            if (n > lines) lines = n;
        }
        if (lines > 20) lines = 20;
        int rowH = 15 * lines + 6;
        char hb[64];
        sprintf_s(hb, sizeof(hb), "<row r=\"%d\" ht=\"%d\" customHeight=\"1\">", r, rowH);
        std::string line = hb;
        line += StrCell(1, r, w.number, 4);
        line += StrCell(2, r, w.equipment, 4);
        line += StrCell(3, r, w.type, 4);
        line += StrCell(4, r, w.status, 4);
        line += StrCell(5, r, w.shift, 4);
        line += StrCell(6, r, w.executors, 4);
        line += NumCell(7, r, _wtof(w.hours.c_str()), 6);
        line += StrCell(8, r, desc, 5);
        line += "</row>";
        rows += line;
        total += _wtof(w.hours.c_str());
        r++;
    }

    // the total line
    rows += "<row r=\"" + std::to_string(r) + "\" ht=\"22\" customHeight=\"1\">";
    rows += StrCell(1, r, L"الإجمالي", 8);
    for (int c = 2; c <= 6; c++) rows += "<c r=\"" + CellRef(c, r) + "\" s=\"8\"/>";
    rows += NumCell(7, r, total, 6);
    rows += StrCell(8, r, Fmt(L"عدد الأعمال: %d", (int)doc.works.size()), 8);
    rows += "</row>";

    std::string colDefs;
    for (int c = 1; c <= 8; c++)
        colDefs += "<col min=\"" + std::to_string(c) + "\" max=\"" + std::to_string(c) +
                   "\" width=\"" + std::to_string(colW[c]) + "\" customWidth=\"1\"/>";

    std::string sheet =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<worksheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\">"
        "<sheetPr><pageSetUpPr fitToPage=\"1\"/></sheetPr>"
        "<sheetViews><sheetView rightToLeft=\"1\" tabSelected=\"1\" workbookViewId=\"0\">"
        "<pane ySplit=\"3\" topLeftCell=\"A4\" activePane=\"bottomLeft\" state=\"frozen\"/>"
        "</sheetView></sheetViews>"
        "<sheetFormatPr defaultRowHeight=\"18\"/>"
        "<cols>" + colDefs + "</cols>"
        "<sheetData>" + rows + "</sheetData>"
        // CT_Worksheet fixes the order of these elements: autoFilter, then
        // mergeCells, then pageMargins. Excel rejects the sheet if they swap.
        "<autoFilter ref=\"A3:H" + std::to_string(r - 1) + "\"/>"
        "<mergeCells count=\"1\"><mergeCell ref=\"A1:H1\"/></mergeCells>"
        "<pageMargins left=\"0.4\" right=\"0.4\" top=\"0.6\" bottom=\"0.6\" header=\"0.3\" footer=\"0.3\"/>"
        "</worksheet>";

    std::string workbook =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<workbook xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\" "
        "xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\">"
        "<sheets><sheet name=\"التقرير\" sheetId=\"1\" r:id=\"rId1\"/></sheets>"
        "</workbook>";

    std::string wbRels =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
        "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet\" Target=\"worksheets/sheet1.xml\"/>"
        "<Relationship Id=\"rId2\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles\" Target=\"styles.xml\"/>"
        "</Relationships>";

    std::string rootRels =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
        "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"xl/workbook.xml\"/>"
        "</Relationships>";

    std::string types =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
        "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
        "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
        "<Override PartName=\"/xl/workbook.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml\"/>"
        "<Override PartName=\"/xl/worksheets/sheet1.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml\"/>"
        "<Override PartName=\"/xl/styles.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml\"/>"
        "</Types>";

    Zip zip;
    zip.Add("[Content_Types].xml", types);
    zip.Add("_rels/.rels", rootRels);
    zip.Add("xl/workbook.xml", workbook);
    zip.Add("xl/_rels/workbook.xml.rels", wbRels);
    zip.Add("xl/styles.xml", kStyles);
    zip.Add("xl/worksheets/sheet1.xml", sheet);
    zip.Finish();

    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) { err = L"تعذر إنشاء ملف الإكسل: " + path; return false; }
    DWORD written = 0;
    BOOL ok = WriteFile(h, zip.out.data(), (DWORD)zip.out.size(), &written, nullptr);
    CloseHandle(h);
    if (!ok || written != zip.out.size()) { err = L"تعذر كتابة ملف الإكسل."; return false; }
    return true;
}

}  // namespace ui
