// A small PDF writer for the printed reports, no browser and no printer.
// Arabic is shaped here (contextual forms + lam-alef) and drawn in visual order,
// and every glyph is written as a filled vector outline taken from the bundled
// font's own glyf table: the file carries no font, no widths and no text layer,
// so Acrobat, poppler, the Windows viewer and a printer all draw the same shapes.
#include "ui.h"
#include "hb.h"
#include <map>
#include <string>
#include <vector>

namespace ui {
namespace {

// ---------------------------------------------------------------- byte buffer
struct Bytes {
    std::string s;
    void put(const std::string& v) { s += v; }
    void putc(char c) { s += c; }
    void num(double v, int decimals = 2) {
        char b[64];
        sprintf_s(b, sizeof(b), "%.*f", decimals, v);
        s += b;
    }
    void i(int v) {
        char b[32];
        sprintf_s(b, sizeof(b), "%d", v);
        s += b;
    }
    void hex(unsigned v) {
        char b[16];
        sprintf_s(b, sizeof(b), "%04X", v & 0xFFFF);
        s += b;
    }
    size_t size() const { return s.size(); }
};

std::string Utf8Of(const wstring& w) { return WToUtf8(w); }

void Stage(const wchar_t* what);

// ---------------------------------------------------------------- TrueType
// one outline point in font units; off-curve points are quadratic control points
struct OutPt {
    double x = 0, y = 0;
    bool on = true;
};

struct Ttf {
    std::vector<unsigned char> data;
    int numGlyphs = 0, unitsPerEm = 1000, numberOfHMetrics = 0;
    int ascender = 800, descender = -200, capHeight = 700;
    int xMin = 0, yMin = 0, xMax = 0, yMax = 0;
    std::vector<unsigned> advance;          // font units per glyph
    std::map<unsigned, unsigned> cmap;      // codepoint -> glyph id
    bool loaded_ok = false;

    unsigned u16(size_t p) const {
        if (p + 1 >= data.size()) return 0;
        return (unsigned)data[p] * 256u + data[p + 1];
    }
    unsigned i16(size_t p) const { return (unsigned)(short)u16(p); }
    unsigned u32(size_t p) const {
        if (p + 3 >= data.size()) return 0;
        return ((unsigned)data[p] << 24) | ((unsigned)data[p + 1] << 16) |
               ((unsigned)data[p + 2] << 8) | data[p + 3];
    }
    size_t table(const char* tag) const {
        size_t n = u16(4);
        if (n > 64) n = 64;
        for (size_t i = 0; i < n; i++) {
            size_t rec = 12 + i * 16;
            if (data[rec] == (unsigned char)tag[0] && data[rec + 1] == (unsigned char)tag[1] &&
                data[rec + 2] == (unsigned char)tag[2] && data[rec + 3] == (unsigned char)tag[3])
                return u32(rec + 8);
        }
        return 0;
    }
    bool load(const unsigned char* p, size_t n) {
        if (n < 1024 || p[0] != 0 || p[1] != 1 || p[2] != 0 || p[3] != 0) return false;
        data.assign(p, p + n);
        Stage(L"ttf:header ok");
        size_t head = table("head");
        size_t hhea = table("hhea");
        size_t maxp = table("maxp");
        size_t hmtx = table("hmtx");
        size_t cm = table("cmap");
        if (!head || !hhea || !maxp || !hmtx || !cm) { Stage(L"ttf:missing table"); return false; }
        Stage(L"ttf:tables found");
        unitsPerEm = (int)u16(head + 18);
        xMin = (int)i16(head + 36);
        yMin = (int)i16(head + 38);
        xMax = (int)i16(head + 40);
        yMax = (int)i16(head + 42);
        numberOfHMetrics = (int)u16(hhea + 34);
        ascender = (int)i16(hhea + 4);
        descender = (int)i16(hhea + 6);
        numGlyphs = (int)u16(maxp + 4);
        advance.assign(numGlyphs, unitsPerEm / 2);
        unsigned last = unitsPerEm / 2;
        for (int g = 0; g < numGlyphs; g++) {
            if (g < numberOfHMetrics) last = u16(hmtx + (size_t)g * 4);
            advance[g] = last;
        }
        size_t os2 = table("OS/2");
        if (os2) {
            int v = (int)i16(os2 + 88);
            if (v > 0) capHeight = v;
        }
        // cmap: prefer format 4 (BMP); format 12 handled too
        size_t nsub = u16(cm + 2);
        size_t best = 0;
        for (size_t i = 0; i < nsub; i++) {
            size_t rec = cm + 4 + i * 8;
            unsigned pid = u16(rec), eid = u16(rec + 2);
            size_t off = cm + u32(rec + 4);
            unsigned fmt = u16(off);
            if ((pid == 3 && (eid == 1 || eid == 10)) || (pid == 0)) {
                if (fmt == 4 || fmt == 12) { best = off; if (fmt == 12) break; }
            }
        }
        if (!best) { Stage(L"ttf:no cmap subtable"); return false; }
        Stage(L"ttf:cmap subtable");
        unsigned fmt = u16(best);
        if (fmt == 4) {
            unsigned segX2 = u16(best + 6);
            size_t endP = best + 14;
            size_t startP = endP + segX2 + 2;
            size_t deltaP = startP + segX2;
            size_t rangeP = deltaP + segX2;
            for (unsigned s = 0; s < segX2 / 2; s++) {
                unsigned end = u16(endP + s * 2);
                unsigned start = u16(startP + s * 2);
                unsigned delta = u16(deltaP + s * 2);
                unsigned ro = u16(rangeP + s * 2);
                if (start == 0xFFFF) continue;
                for (unsigned c = start; c <= end && c != 0xFFFF; c++) {
                    unsigned g = 0;
                    if (ro == 0) g = (c + delta) & 0xFFFF;
                    else {
                        size_t gp = rangeP + s * 2 + ro + (c - start) * 2;
                        if (gp + 1 < data.size()) {
                            g = u16(gp);
                            if (g) g = (g + delta) & 0xFFFF;
                        }
                    }
                    if (g && g < (unsigned)numGlyphs) cmap[c] = g;
                }
            }
        } else {
            unsigned nGroups = u32(best + 12);
            for (unsigned g = 0; g < nGroups; g++) {
                size_t p = best + 16 + (size_t)g * 12;
                unsigned sc = u32(p), ec = u32(p + 4), sg = u32(p + 8);
                if (ec - sc > 20000) continue;
                for (unsigned c = sc; c <= ec; c++) {
                    unsigned gid = sg + (c - sc);
                    if (gid < (unsigned)numGlyphs) cmap[c] = gid;
                }
            }
        }
        Stage(cmap.empty() ? L"ttf:cmap empty" : L"ttf:cmap ready");
        return !cmap.empty();
    }
    unsigned gid(unsigned cp) const {
        std::map<unsigned, unsigned>::const_iterator it = cmap.find(cp);
        return it == cmap.end() ? 0 : it->second;
    }
    double widthOf(unsigned cp) const {
        unsigned g = gid(cp);
        return advance.empty() ? 0.5 : (double)advance[g < advance.size() ? g : 0] / unitsPerEm;
    }

    unsigned char at(size_t i) const { return i < data.size() ? data[i] : 0; }

    // The glyph's contours in font units, straight out of glyf/loca. This is what
    // makes the PDF independent of any font: the writer draws these outlines.
    bool Outline(unsigned gid, std::vector<std::vector<OutPt> >& out, int depth = 0) const {
        if (depth > 5 || gid >= (unsigned)numGlyphs) return false;
        size_t loca = table("loca"), glyf = table("glyf"), head = table("head");
        if (!loca || !glyf || !head) return false;
        size_t a, b;
        if (i16(head + 50)) { a = u32(loca + (size_t)gid * 4); b = u32(loca + (size_t)gid * 4 + 4); }
        else { a = (size_t)u16(loca + (size_t)gid * 2) * 2; b = (size_t)u16(loca + (size_t)gid * 2 + 2) * 2; }
        if (b <= a) return true;                    // empty glyph: the space
        size_t g = glyf + a;
        if (g + 10 > data.size()) return false;
        int nCont = (int)(short)u16(g);
        if (nCont < 0) {
            size_t q = g + 10;
            bool any = false;
            while (q + 4 <= data.size()) {
                unsigned flags = u16(q), cg = u16(q + 2);
                q += 4;
                double dx, dy;
                if (flags & 0x0001) { dx = (short)u16(q); dy = (short)u16(q + 2); q += 4; }
                else { dx = (signed char)at(q); dy = (signed char)at(q + 1); q += 2; }
                double sx = 1, sy = 1;
                if (flags & 0x0008) { sx = sy = (short)u16(q) / 16384.0; q += 2; }
                else if (flags & 0x0040) { sx = (short)u16(q) / 16384.0; sy = (short)u16(q + 2) / 16384.0; q += 4; }
                else if (flags & 0x0080) { sx = (short)u16(q) / 16384.0; sy = (short)u16(q + 6) / 16384.0; q += 8; }
                std::vector<std::vector<OutPt> > part;
                if (Outline(cg, part, depth + 1)) {
                    for (size_t i = 0; i < part.size(); i++) {
                        for (size_t k = 0; k < part[i].size(); k++) {
                            part[i][k].x = part[i][k].x * sx + dx;
                            part[i][k].y = part[i][k].y * sy + dy;
                        }
                        out.push_back(part[i]);
                    }
                    any = true;
                }
                if (!(flags & 0x0020)) break;       // MORE_COMPONENTS
            }
            return any;
        }
        if (nCont == 0) return true;
        size_t q = g + 10;
        std::vector<unsigned> endPts((size_t)nCont);
        for (int i = 0; i < nCont; i++) { endPts[i] = u16(q); q += 2; }
        unsigned nPts = endPts[(size_t)nCont - 1] + 1;
        q += 2 + u16(q);                            // skip the instructions
        std::vector<unsigned char> fl;
        while (fl.size() < nPts && q < data.size()) {
            unsigned char f = at(q++);
            fl.push_back(f);
            if (f & 8) { unsigned char r = at(q++); for (int k = 0; k < r && fl.size() < nPts; k++) fl.push_back(f); }
        }
        if (fl.size() < nPts) return false;
        std::vector<int> xs(nPts), ys(nPts);
        int v = 0;
        for (unsigned i = 0; i < nPts; i++) {
            unsigned char f = fl[i];
            if (f & 2) { unsigned char dd = at(q++); v += (f & 16) ? dd : -dd; }
            else if (!(f & 16)) { v += (short)u16(q); q += 2; }
            xs[i] = v;
        }
        v = 0;
        for (unsigned i = 0; i < nPts; i++) {
            unsigned char f = fl[i];
            if (f & 4) { unsigned char dd = at(q++); v += (f & 32) ? dd : -dd; }
            else if (!(f & 32)) { v += (short)u16(q); q += 2; }
            ys[i] = v;
        }
        unsigned start = 0;
        for (int i = 0; i < nCont; i++) {
            std::vector<OutPt> c;
            for (unsigned k = start; k <= endPts[(size_t)i] && k < nPts; k++) {
                OutPt pt;
                pt.x = xs[k];
                pt.y = ys[k];
                pt.on = (fl[k] & 1) != 0;
                c.push_back(pt);
            }
            if (c.size() > 1) out.push_back(c);
            start = endPts[(size_t)i] + 1;
        }
        return true;
    }
};

Ttf g_font;
bool g_fontTried = false;

wstring g_fontError;
wstring g_stagePath;

void Stage(const wchar_t* what) {
    if (g_stagePath.empty()) return;
    HANDLE h = CreateFileW(g_stagePath.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr,
                           OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    std::string u = WToUtf8(wstring(what) + L"\n");
    DWORD w = 0;
    WriteFile(h, u.data(), (DWORD)u.size(), &w, nullptr);
    CloseHandle(h);
}

bool LoadFont() {
    if (g_fontTried) return g_font.loaded_ok;
    g_fontTried = true;
    HRSRC r = FindResourceW(nullptr, MAKEINTRESOURCEW(2001), RT_RCDATA);
    if (r) {
        HGLOBAL h = LoadResource(nullptr, r);
        if (h) {
            const unsigned char* p = (const unsigned char*)LockResource(h);
            DWORD n = SizeofResource(nullptr, r);
            if (p && n) {
                Stage(L"font:resource found");
                g_font.loaded_ok = g_font.load(p, n);
            }
            else g_fontError = L"resource locked empty";
        } else {
            g_fontError = L"LoadResource failed";
        }
    } else {
        g_fontError = Fmt(L"FindResource failed (%d)", (int)GetLastError());
    }
    if (!g_font.loaded_ok) {
        // fallback: the font file next to the program, for a build without resources
        wstring path = JoinPath(ExeFolder(), L"fonts\\NotoSansArabic-Static.ttf");
        HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                               FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f != INVALID_HANDLE_VALUE) {
            DWORD size = GetFileSize(f, nullptr);
            std::vector<unsigned char> buf(size);
            DWORD got = 0;
            ReadFile(f, buf.data(), size, &got, nullptr);
            CloseHandle(f);
            if (got == size) {
                g_font.loaded_ok = g_font.load(buf.data(), buf.size());
                if (!g_font.loaded_ok) g_fontError += L" + file font rejected";
            }
        } else {
            g_fontError += L" + no font file";
        }
    }
    return g_font.loaded_ok;
}

// ---------------------------------------------------------------- shaping
// HarfBuzz does the shaping, the same library a browser or a text engine uses:
// it applies the font's own GSUB (init/medi/fina/isol, lam-alef ligatures) and
// GPOS (where the dots and hamza sit). The old hand-written table mapped every
// letter to the legacy U+FE70..U+FEFF presentation-form glyphs, which in this
// font are standalone shapes: they are not designed to butt together and they
// carry no mark positioning, which is why the letters read as stuck together.
struct Glyph {
    unsigned gid = 0;
    double width = 0;      // x advance, as a fraction of the em
    double xo = 0, yo = 0; // GPOS offset, as a fraction of the em
};

hb_font_t* g_hbFont = nullptr;

bool InitShape() {
    if (g_hbFont) return true;
    if (g_font.data.empty()) return false;
    hb_blob_t* blob = hb_blob_create((const char*)g_font.data.data(), (unsigned)g_font.data.size(),
                                     HB_MEMORY_MODE_READONLY, nullptr, nullptr);
    hb_face_t* face = hb_face_create(blob, 0);
    unsigned glyphCount = hb_face_get_glyph_count(face);
    g_hbFont = hb_font_create(face);
    hb_face_destroy(face);
    hb_blob_destroy(blob);
    if (!g_hbFont || glyphCount == 0) {
        if (g_hbFont) hb_font_destroy(g_hbFont);
        g_hbFont = nullptr;
        return false;
    }
    hb_font_set_scale(g_hbFont, g_font.unitsPerEm, g_font.unitsPerEm);
    return true;
}

bool IsArabicChar(unsigned c) {
    return (c >= 0x0600 && c <= 0x06FF) || (c >= 0x0750 && c <= 0x077F) ||
           (c >= 0xFB50 && c <= 0xFDFF) || (c >= 0xFE70 && c <= 0xFEFF);
}
bool IsDigitChar(unsigned c) { return (c >= '0' && c <= '9') || (c >= 0x0660 && c <= 0x0669); }
bool IsLatinChar(unsigned c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }
bool IsHaraka(unsigned c) { return (c >= 0x064B && c <= 0x065F) || c == 0x0670 || c == 0x0640; }

// one run of text, one direction, shaped by HarfBuzz
void ShapeRun(const wstring& s, bool rtl, std::vector<Glyph>& out) {
    if (!g_hbFont || s.empty()) return;
    hb_buffer_t* buf = hb_buffer_create();
    hb_buffer_add_utf16(buf, (const uint16_t*)s.c_str(), (int)s.size(), 0, (int)s.size());
    hb_buffer_set_direction(buf, rtl ? HB_DIRECTION_RTL : HB_DIRECTION_LTR);
    hb_buffer_set_script(buf, rtl ? HB_SCRIPT_ARABIC : HB_SCRIPT_LATIN);
    hb_buffer_set_language(buf, hb_language_from_string("ar", -1));
    hb_shape(g_hbFont, buf, nullptr, 0);
    unsigned n = hb_buffer_get_length(buf);
    const hb_glyph_info_t* info = hb_buffer_get_glyph_infos(buf, nullptr);
    const hb_glyph_position_t* pos = hb_buffer_get_glyph_positions(buf, nullptr);
    const double upem = g_font.unitsPerEm > 0 ? (double)g_font.unitsPerEm : 1000.0;
    for (unsigned i = 0; i < n; i++) {
        Glyph g;
        g.gid = info[i].codepoint;
        g.width = pos[i].x_advance / upem;
        g.xo = pos[i].x_offset / upem;
        g.yo = pos[i].y_offset / upem;
        out.push_back(g);
    }
    hb_buffer_destroy(buf);
}

// ---------------------------------------------------------------- runs and bidi
enum Dir { D_RTL, D_LTR };

struct Run {
    Dir dir;
    wstring text;
};

std::vector<Run> SplitRuns(const wstring& line) {
    // resolve every character to a direction first: a neutral between two
    // different strong directions takes the base direction (right to left), which
    // is what puts the bracket of «2026-12-24 (الخميس)» on the correct side
    std::vector<int> dir(line.size(), 0);      // 1 = rtl, 2 = ltr, 0 = neutral
    for (size_t i = 0; i < line.size(); i++) {
        unsigned c = (unsigned)line[i];
        if (IsArabicChar(c) || IsHaraka(c)) dir[i] = 1;
        else if (IsDigitChar(c) || IsLatinChar(c)) dir[i] = 2;
    }
    std::vector<int> out(line.size(), 1);
    for (size_t i = 0; i < line.size(); i++) {
        if (dir[i]) { out[i] = dir[i]; continue; }
        int prev = 0, next = 0;
        for (size_t k = i; k-- > 0;) if (dir[k]) { prev = dir[k]; break; }
        for (size_t k = i + 1; k < line.size(); k++) if (dir[k]) { next = dir[k]; break; }
        if (prev && next) out[i] = (prev == next) ? prev : 1;
        else if (prev) out[i] = prev;
        else if (next) out[i] = next;
        else out[i] = 1;
    }
    std::vector<Run> runs;
    for (size_t i = 0; i < line.size(); i++) {
        Dir d = (out[i] == 2) ? D_LTR : D_RTL;
        if (runs.empty() || runs.back().dir != d) {
            Run r;
            r.dir = d;
            runs.push_back(r);
        }
        runs.back().text += line[i];              // HarfBuzz mirrors brackets in RTL
    }
    return runs;
}

// visual glyph order for one line, right to left base
void VisualGlyphs(const wstring& line, std::vector<Glyph>& out) {
    std::vector<Run> runs = SplitRuns(line);
    for (size_t i = runs.size(); i-- > 0;) {
        std::vector<Glyph> gs;
        ShapeRun(runs[i].text, runs[i].dir == D_RTL, gs);
        // HarfBuzz hands the glyphs back in visual order already, leftmost first,
        // whichever direction the run runs in. Reversing them here flipped the
        // whole line.
        for (size_t k = 0; k < gs.size(); k++) out.push_back(gs[k]);
    }
}

double MeasureLine(const wstring& line, double size) {
    std::vector<Glyph> gs;
    VisualGlyphs(line, gs);
    double w = 0;
    for (size_t i = 0; i < gs.size(); i++) w += gs[i].width;
    return w * size;
}

// word wrap on the logical text
std::vector<wstring> WrapText(const wstring& text, double size, double maxW) {
    std::vector<wstring> lines;
    size_t i = 0;
    while (i <= text.size()) {
        size_t nl = text.find(L'\n', i);
        wstring para = text.substr(i, nl == wstring::npos ? wstring::npos : nl - i);
        // split into words
        std::vector<wstring> words;
        wstring cur;
        for (size_t k = 0; k < para.size(); k++) {
            if (para[k] == L' ') {
                if (!cur.empty()) { words.push_back(cur); cur.clear(); }
            } else cur += para[k];
        }
        if (!cur.empty()) words.push_back(cur);
        wstring line;
        for (size_t k = 0; k < words.size(); k++) {
            wstring test = line.empty() ? words[k] : line + L" " + words[k];
            if (!line.empty() && MeasureLine(test, size) > maxW) {
                lines.push_back(line);
                line = words[k];
            } else {
                line = test;
            }
            // a single word longer than the line is cut
            while (MeasureLine(line, size) > maxW && line.size() > 1) {
                size_t cut = line.size();
                while (cut > 1 && MeasureLine(line.substr(0, cut), size) > maxW) cut--;
                lines.push_back(line.substr(0, cut));
                line = line.substr(cut);
            }
        }
        lines.push_back(line);
        if (nl == wstring::npos) break;
        i = nl + 1;
    }
    return lines;
}

// ---------------------------------------------------------------- PDF objects
struct Pdf {
    std::string out;
    std::vector<size_t> offs;
    int count = 0;

    int Add(const std::string& body) {
        count++;
        offs.push_back(out.size());
        char hdr[32];
        sprintf_s(hdr, sizeof(hdr), "%d 0 obj\n", count);
        out += hdr;
        out += body;
        out += "\nendobj\n";
        return count;
    }
    int AddStream(const std::string& dict, const std::string& data) {
        char len[32];
        sprintf_s(len, sizeof(len), "%d", (int)data.size());
        std::string body = "<< " + dict + " /Length " + len + " >>\nstream\n";
        body += data;
        body += "\nendstream";
        return Add(body);
    }
    void Finish(const std::string& rootRef) {
        size_t xref = out.size();
        char b[64];
        sprintf_s(b, sizeof(b), "xref\n0 %d\n", count + 1);
        out += b;
        out += "0000000000 65535 f \n";
        for (size_t i = 0; i < offs.size(); i++) {
            sprintf_s(b, sizeof(b), "%010d 00000 n \n", (int)offs[i]);
            out += b;
        }
        sprintf_s(b, sizeof(b), "trailer\n<< /Size %d /Root %s >>\nstartxref\n%d\n%%%%EOF\n",
                  count + 1, rootRef.c_str(), (int)xref);
        out += b;
    }
};

// ---------------------------------------------------------------- page layout
struct Page {
    std::string content;
    void rect(double x, double y, double w, double h, bool fill, unsigned rgb, double radius) {
        (void)rgb;
        char n[256];
        std::string path;
        if (radius <= 0.01) {
            sprintf_s(n, sizeof(n), "%.2f %.2f %.2f %.2f re %s\n", x, y, w, h, fill ? "f" : "S");
            content += n;
            return;
        }
        double k = 0.5523 * radius;
        struct P2 { double x, y; };
        P2 pts[4][3] = {
            { { x + w - radius, y }, { x + w - radius + k, y }, { x + w, y + radius - k } },
            { { x + w, y + h - radius + k }, { x + w - radius + k, y + h }, { x + w - radius, y + h } },
            { { x + radius + k, y + h }, { x + radius, y + h - radius + k }, { x + radius, y + h - radius } },
            { { x + radius, y + radius + k }, { x + radius - k, y + radius }, { x + radius, y + radius } },
        };
        sprintf_s(n, sizeof(n), "%.2f %.2f m\n", x + w - radius, y);
        path += n;
        for (int i = 0; i < 4; i++) {
            sprintf_s(n, sizeof(n), "%.2f %.2f %.2f %.2f %.2f %.2f c\n",
                      pts[i][0].x, pts[i][0].y, pts[i][1].x, pts[i][1].y, pts[i][2].x, pts[i][2].y);
            path += n;
        }
        path += "h ";
        path += fill ? "f\n" : "S\n";
        content += path;
    }
    void fillColor(unsigned rgb) {
        char b[64];
        sprintf_s(b, sizeof(b), "%.3f %.3f %.3f rg\n", ((rgb >> 16) & 0xFF) / 255.0,
                  ((rgb >> 8) & 0xFF) / 255.0, (rgb & 0xFF) / 255.0);
        content += b;
    }
    void strokeColor(unsigned rgb) {
        char b[64];
        sprintf_s(b, sizeof(b), "%.3f %.3f %.3f RG\n", ((rgb >> 16) & 0xFF) / 255.0,
                  ((rgb >> 8) & 0xFF) / 255.0, (rgb & 0xFF) / 255.0);
        content += b;
    }
    void line(double x1, double y1, double x2, double y2) {
        char b[128];
        sprintf_s(b, sizeof(b), "%.2f %.2f m %.2f %.2f l S\n", x1, y1, x2, y2);
        content += b;
    }
};

// Write one glyph's contours as a filled PDF path. TrueType stores quadratic
// curves as off-curve control points; PDF has no quadratic operator, so each one
// becomes a cubic «v» (current point, control, end) with the control point shared
// by both ends, which is exactly the same curve.
void EmitGlyph(std::string& out, const std::vector<std::vector<OutPt> >& contours,
               double x0, double baseY, double scale) {
    char b[160];
    for (size_t c = 0; c < contours.size(); c++) {
        const std::vector<OutPt>& pts = contours[c];
        size_t n = pts.size();
        if (n < 2) continue;
        std::vector<OutPt> ring;
        size_t st = 0;
        while (st < n && !pts[st].on) st++;
        if (st == n) {
            OutPt m;
            m.x = (pts[n - 1].x + pts[0].x) / 2;
            m.y = (pts[n - 1].y + pts[0].y) / 2;
            m.on = true;
            ring.push_back(m);
            for (size_t i = 0; i < n; i++) ring.push_back(pts[i]);
        } else {
            for (size_t i = 0; i < n; i++) ring.push_back(pts[(st + i) % n]);
        }
        const OutPt start = ring[0];
        sprintf_s(b, sizeof(b), "%.2f %.2f m\n", x0 + start.x * scale, baseY + start.y * scale);
        out += b;
        bool haveCtrl = false;
        OutPt ctrl;
        for (size_t i = 1; i <= ring.size(); i++) {
            OutPt pt = ring[i % ring.size()];
            if (pt.on) {
                if (haveCtrl) {
                    sprintf_s(b, sizeof(b), "%.2f %.2f %.2f %.2f v\n",
                              x0 + ctrl.x * scale, baseY + ctrl.y * scale,
                              x0 + pt.x * scale, baseY + pt.y * scale);
                    haveCtrl = false;
                } else {
                    sprintf_s(b, sizeof(b), "%.2f %.2f l\n", x0 + pt.x * scale, baseY + pt.y * scale);
                }
                out += b;
            } else if (haveCtrl) {
                OutPt mid;
                mid.x = (ctrl.x + pt.x) / 2;
                mid.y = (ctrl.y + pt.y) / 2;
                sprintf_s(b, sizeof(b), "%.2f %.2f %.2f %.2f v\n",
                          x0 + ctrl.x * scale, baseY + ctrl.y * scale,
                          x0 + mid.x * scale, baseY + mid.y * scale);
                out += b;
                ctrl = pt;
            } else {
                ctrl = pt;
                haveCtrl = true;
            }
        }
        out += "h\n";
    }
}

struct Doc {
    std::vector<Page> pages;
    double W = 595.28, H = 841.89;
    double margin = 34;
    double y = 0;                 // current top-down y
    std::vector<wstring> footerLeft;   // per page footer (left side)
    wstring footerRight;               // right side text (page n of m added later)
    int pageIndex = 0;

    Page& P() { return pages.back(); }
    void newPage() {
        pages.push_back(Page());
        y = margin;
        pageIndex = (int)pages.size();
    }
    double pdfY(double topDown) const { return H - topDown; }

    void textCentered(const wstring& s, double centerX, double topY, double size,
                      unsigned rgb) {
        double w = MeasureLine(s, size);
        text(s, centerX + w / 2, topY, size, rgb, true);
    }
    void text(const wstring& s, double xRight, double topY, double size, unsigned rgb,
              bool alignRight = true) {
        std::vector<Glyph> gs;
        VisualGlyphs(s, gs);
        double w = 0;
        for (size_t i = 0; i < gs.size(); i++) w += gs[i].width * size;
        double x = alignRight ? xRight - w : xRight;
        Page& p = P();
        p.fillColor(rgb);
        const double upem = g_font.unitsPerEm > 0 ? (double)g_font.unitsPerEm : 1000.0;
        const double scale = size / upem;
        const double baseY = pdfY(topY);
        double pen = x;
        std::string path;
        for (size_t i = 0; i < gs.size(); i++) {
            if (gs[i].gid) {
                std::vector<std::vector<OutPt> > contours;
                g_font.Outline(gs[i].gid, contours);
                EmitGlyph(path, contours, pen + gs[i].xo * size, baseY + gs[i].yo * size, scale);
            }
            pen += gs[i].width * size;
        }
        if (!path.empty()) {
            p.content += path;
            p.content += "f\n";
        }
    }

    // left-aligned at an explicit x, for the footer
    void textLeft(const wstring& s, double xLeft, double topY, double size, unsigned rgb) {
        text(s, xLeft, topY, size, rgb, false);
    }

    // draws wrapped text, returns the new top-down y; may start a new page
    double para(const wstring& s, double xRight, double topY, double size, unsigned rgb,
                double maxW, double lineH, bool mayBreak) {
        std::vector<wstring> lines = WrapText(s, size, maxW);
        double ty = topY;
        for (size_t i = 0; i < lines.size(); i++) {
            if (mayBreak && ty > H - margin - 30) {
                newPage();
                ty = margin;
            }
            text(lines[i], xRight, ty + size * 0.85, size, rgb, true);
            ty += lineH;
        }
        return ty;
    }
};

// ---------------------------------------------------------------- the report page
const unsigned kInk = 0x1F2A33, kMuted = 0x5B6B7A, kNavy = 0x17233A, kAccent = 0x1B6FA8;
const unsigned kBorder = 0xDCE4EA, kSoft = 0xF3F6F8, kWarnBg = 0xFFF7ED, kWarnInk = 0x9A3412;

bool BuildPdf(const biz::ReportDoc& doc, const wstring& printedOn, std::string& out, wstring& err) {
    Stage(L"font");
    if (!LoadFont()) {
        err = L"خط التقرير غير موجود في البرنامج." + g_fontError;
        return false;
    }
    if (!InitShape()) {
        err = L"\u062a\u0639\u0630\u0631 \u062a\u0634\u0643\u064a\u0644 \u0646\u0635 \u0627\u0644\u062a\u0642\u0631\u064a\u0631." + g_fontError;
        return false;
    }

    Doc d;
    d.newPage();
    const double right = d.W - d.margin;
    const double left = d.margin;
    const double contentW = right - left;

    // ---- header band
    d.P().fillColor(kNavy);
    d.P().rect(0, d.pdfY(54), d.W, 54, true, kNavy, 0);
    d.text(L"سجل الأعمال اليومية", right, 14, 15, 0xFFFFFF, true);
    d.text(L"محطة أبوقير الجديدة · إدارة GIS", right, 34, 8.5, 0xBCC9DA, true);
    d.text(L"تاريخ الطباعة: " + printedOn, left + 150, 14, 8.5, 0xBCC9DA, true);
    d.text(L"WorkLog — نسخة سطح المكتب", left + 150, 34, 8, 0x8FA3BA, true);

    double y = 74;
    d.text(doc.title, right, y, 17, kNavy, true);
    y += 24;
    if (!doc.subtitle.empty()) {
        y = d.para(doc.subtitle, right, y, 9, kMuted, contentW, 14, false);
    }
    if (!doc.note.empty()) {
        y += 2;
        std::vector<wstring> nl = WrapText(doc.note, 9, contentW - 16);
        double h = nl.size() * 13 + 12;
        d.P().fillColor(kWarnBg);
        d.P().rect(left, d.pdfY(y + h), contentW, h, true, kWarnBg, 5);
        double ty = y + 7;
        for (size_t i = 0; i < nl.size(); i++) {
            d.text(nl[i], right - 8, ty + 9, 9, kWarnInk, true);
            ty += 13;
        }
        y += h + 6;
    }

    // ---- summary cards
    if (!doc.stats.empty()) {
        y += 4;
        int n = (int)doc.stats.size();
        double gap = 7;
        double boxW = (contentW - gap * (n - 1)) / n;
        double boxH = 40;
        for (int i = 0; i < n; i++) {
            double bx = right - boxW - i * (boxW + gap);
            d.P().fillColor(kSoft);
            d.P().rect(bx, d.pdfY(y + boxH), boxW, boxH, true, kSoft, 6);
            d.P().strokeColor(kBorder);
            d.P().rect(bx, d.pdfY(y + boxH), boxW, boxH, false, kBorder, 6);
            d.textCentered(doc.stats[i].value, bx + boxW / 2, y + 8, 15, kAccent);
            d.textCentered(doc.stats[i].label, bx + boxW / 2, y + 26, 7.5, kMuted);
        }
        y += boxH + 10;
    }

    // ---- one card per work
    for (size_t i = 0; i < doc.works.size(); i++) {
        const biz::ReportWork& w = doc.works[i];
        std::vector<wstring> descLines = WrapText(w.description.empty() ? wstring(L"—") : w.description, 9, contentW - 28);
        std::vector<wstring> stopLines;
        if (!w.stopReason.empty()) stopLines = WrapText(w.stopReason, 9, contentW - 28);

        double cardH = 16 + 18 + 3 * 13 + 16 + descLines.size() * 13 + 10;
        if (!stopLines.empty()) cardH += stopLines.size() * 13 + 20;

        if (y + cardH > d.H - d.margin - 34) {
            d.newPage();
            y = d.margin;
        }
        double cardTop = y;
        d.P().strokeColor(kBorder);
        d.P().rect(left, d.pdfY(cardTop + cardH), contentW, cardH, false, kBorder, 6);

        double ty = cardTop + 12;
        // header row: number + date on the right, status pill on the left
        d.text(w.number, right - 12, ty, 11, kAccent, true);
        double numW = MeasureLine(w.number, 11);
        d.text(w.date, right - 12 - numW - 8, ty, 8.5, kMuted, true);
        // pill
        double pillW = MeasureLine(w.status, 7.5) + 16;
        double pillH = 13;
        double pillX = left + 12;
        d.P().fillColor(kSoft);
        d.P().rect(pillX, d.pdfY(ty + pillH), pillW, pillH, true, kSoft, 6.5);
        d.text(w.status, pillX + pillW - 8, ty + 3.2, 7.5, kMuted, true);

        ty += 18;
        d.P().strokeColor(0xEEF2F5);
        d.P().line(left + 10, d.pdfY(ty), right - 10, d.pdfY(ty));

        ty += 6;
        double colRight = right - 12;
        double colLeft = left + contentW / 2 + 6;
        d.text(L"المعدة", colRight, ty + 7, 8.5, kMuted, true);
        d.text(w.equipment, colRight - MeasureLine(L"المعدة", 8.5) - 8, ty + 7, 9, kInk, true);
        d.text(L"نوع العمل", colLeft, ty + 7, 8.5, kMuted, true);
        d.text(w.type, colLeft - MeasureLine(L"نوع العمل", 8.5) - 8, ty + 7, 9, kInk, true);
        ty += 13;
        d.text(L"الوردية", colRight, ty + 7, 8.5, kMuted, true);
        d.text(w.shift, colRight - MeasureLine(L"الوردية", 8.5) - 8, ty + 7, 9, kInk, true);
        d.text(L"المدة", colLeft, ty + 7, 8.5, kMuted, true);
        d.text(w.hours + L" ساعة", colLeft - MeasureLine(L"المدة", 8.5) - 8, ty + 7, 9, kInk, true);
        ty += 13;
        d.text(L"المنفذين", colRight, ty + 7, 8.5, kMuted, true);
        d.text(w.executors.empty() ? wstring(L"—") : w.executors,
               colRight - MeasureLine(L"المنفذين", 8.5) - 8, ty + 7, 9, kInk, true);

        ty += 16;
        d.text(L"وصف العمل", right - 12, ty + 6, 7.5, kMuted, true);
        ty += 12;
        for (size_t k = 0; k < descLines.size(); k++) {
            d.text(descLines[k], right - 14, ty + 8, 9, kInk, true);
            ty += 13;
        }
        if (!stopLines.empty()) {
            ty += 4;
            double boxH = stopLines.size() * 13 + 12;
            d.P().fillColor(kWarnBg);
            d.P().rect(left + 10, d.pdfY(ty + boxH), contentW - 20, boxH, true, kWarnBg, 5);
            double sy = ty + 6;
            for (size_t k = 0; k < stopLines.size(); k++) {
                d.text(stopLines[k], right - 20, sy + 8, 9, kWarnInk, true);
                sy += 13;
            }
            ty += boxH;
        }
        y = cardTop + cardH + 8;
    }

    Stage(L"layout done");
    // ---- footers (page n of m) once the page count is known
    int total = (int)d.pages.size();
    for (size_t i = 0; i < d.pages.size(); i++) {
        Page& p = d.pages[i];
        double fy = d.H - d.margin + 8;
        p.strokeColor(kBorder);
        // fy is measured from the top of the page, so the rule needs the same flip
        // as the footer text; without it the line lands 20pt below the top edge
        p.line(left, d.pdfY(fy + 6), right, d.pdfY(fy + 6));
        wstring leftText = doc.footer.empty() ? wstring(L"سجل الأعمال اليومية") : doc.footer;
        wstring pageText = Fmt(L"صفحة %d من %d", (int)i + 1, total);
        d.pageIndex = (int)i;
        p.fillColor(kMuted);
        d.textLeft(leftText, right - MeasureLine(leftText, 7.5), fy, 7.5, kMuted);
        d.textLeft(pageText, left, fy, 7.5, kMuted);
    }

    Stage(L"footers done");
    // ---- assemble the file in one pass: every object number is known up front,
    // so nothing is patched afterwards and the xref is written from real offsets
    Pdf pdf;
    pdf.out = "%PDF-1.4\n%\xE2\xE3\xCF\xD3\n";
    int nPages = (int)d.pages.size();
    // objects alternate: content 1, page 2, content 3, page 4, ...
    const int pagesObj = 1 + 2 * nPages;
    const int catalogObj = pagesObj + 1;

    for (int i = 0; i < nPages; i++) {
        int contentObj = 1 + 2 * i;
        pdf.AddStream("", d.pages[i].content);
        char pb[320];
        sprintf_s(pb, sizeof(pb),
                  "<< /Type /Page /Parent %d 0 R /MediaBox [0 0 %.2f %.2f] "
                  "/Resources << >> /Contents %d 0 R >>",
                  pagesObj, d.W, d.H, contentObj);
        pdf.Add(pb);
    }
    {
        std::string kids;
        for (int i = 0; i < nPages; i++) {
            char kid[32];
            sprintf_s(kid, sizeof(kid), "%d 0 R ", 2 + 2 * i);
            kids += kid;
        }
        char pb[512];
        sprintf_s(pb, sizeof(pb), "<< /Type /Pages /Kids [%s] /Count %d >>", kids.c_str(), nPages);
        pdf.Add(pb);
    }
    {
        char cb[128];
        sprintf_s(cb, sizeof(cb), "<< /Type /Catalog /Pages %d 0 R >>", pagesObj);
        pdf.Add(cb);
    }
    char root[32];
    sprintf_s(root, sizeof(root), "%d 0 R", catalogObj);
    pdf.Finish(root);
    out = pdf.out;
    return true;
}

}  // namespace

bool WriteReportPdf(const wstring& path, const biz::ReportDoc& doc, wstring& err) {
    g_stagePath = path + L".log";
    DeleteFileW(g_stagePath.c_str());
    Stage(L"start");
    wstring stamp = DateWithDay(TodayIso());
    std::string bytes;
    if (!BuildPdf(doc, stamp, bytes, err)) { Stage(L"build failed"); return false; }
    Stage(L"built");
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) { err = L"تعذر إنشاء ملف الـPDF: " + path; return false; }
    DWORD written = 0;
    BOOL ok = WriteFile(h, bytes.data(), (DWORD)bytes.size(), &written, nullptr);
    CloseHandle(h);
    if (!ok || written != bytes.size()) { err = L"تعذر كتابة ملف الـPDF."; Stage(L"write failed"); return false; }
    Stage(L"done");
    DeleteFileW(g_stagePath.c_str());
    return true;
}

}  // namespace ui
