// =====================================================================================================================
//  Binocular - Report.cpp
//
//  The loudness report: CSV (one row per mix), the timeline CSV (one row per second) and the PDF. In the order of
//  this file:
//
//    Helpers     numbers, CSV fields, the file name
//    CSV         the summary row and the timeline
//    PDF writer  a page of text, lines and shapes, written as PDF 1.4 by hand
//    PDF report  the layout: header, target and result, the spec check, all values, the whole-mix graph, outliers
//
//  2026-12-16, Bernd's wish for a loudness report (see Report.h for why it is built this way).
// =====================================================================================================================

#include "Report.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <sstream>
#include <vector>
#include "SpecCheck.h"

namespace bn {

namespace {

// =====================================================================================================================
//  Helpers
// =====================================================================================================================

double toLufs(double e) {
    return e > 0 ? -0.691 + 10 * std::log10(e) : -200;
}

double toDb(double linear) {
    return linear > 0 ? 20 * std::log10(linear) : -200;
}

// a value with one decimal, or empty when there is none (a spreadsheet then shows an empty cell, not "-200")
std::string valueOrEmpty(double v, double floor = -70) {
    return v > floor ? fixed1(v) : std::string();
}

// a CSV field: quoted when it holds a comma, a quote or a line break (RFC 4180)
std::string csvField(const std::string& s) {
    if (s.find_first_of(",\"\r\n") == std::string::npos)
        return s;
    std::string q = "\"";
    for (char c : s)
        q += c == '"' ? std::string("\"\"") : std::string(1, c);
    return q + "\"";
}

// the measured time as h:mm:ss
std::string duration(int slots) {
    char b[32];
    const int s = slots / 10;
    std::snprintf(b, sizeof b, "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60);
    return b;
}

const char* measureName(int m) {
    return m == 0 ? "Always" : m == 2 ? "Timecode" : "Playback";
}

const char* kindName(OutlierKind k) {
    return k == OutlierKind::truePeak    ? "True peak over the limit"
           : k == OutlierKind::shortTerm ? "Short-term over the maximum"
                                         : "Loud moment";
}

}  // namespace

std::string reportFileStem(const std::string& mixName) {
    std::string s;
    for (unsigned char c : mixName) {
        const bool keep = std::isalnum(c) || c == ' ' || c == '-' || c == '_';
        s += keep ? (char)c : ' ';
    }
    // no doubled or trailing spaces
    std::string t;
    for (char c : s)
        if (!(c == ' ' && (t.empty() || t.back() == ' ')))
            t += c;
    while (!t.empty() && t.back() == ' ')
        t.pop_back();
    return t.empty() ? "Binocular" : t;
}

// =====================================================================================================================
//  CSV
// =====================================================================================================================

// One header line and one row per mix. Comma-separated with a dot as decimal sign, the way most tools read CSV; the
// numbers are plain (no units in the cells), the units are in the header. Why one row (2026-12-16): reports of several
// mixes can be pasted under one another into one sheet, one mix per row. An empty cell means "not measured".
std::string reportCsv(const Analyzer& an, const Target& tg, const ReportInfo& info) {
    const SpecResult spec = checkSpec(an, tg);
    int outliers = 0;
    findOutliers(an, tg, &outliers);
    const bool tc = info.measureMode == 2 && an.lastSlot >= an.firstSlot;
    std::ostringstream o;
    o << "Mix,Date,Binocular,Format,Target,Measure,Start,End,Measured time,Integrated (LUFS),Dialog-gated (LUFS),"
         "Dialog share (%),Loudness range (LU),True peak max (dBTP),Max momentary (LUFS),Max short-term (LUFS),"
         "Result,Outliers,Leq(m) (dB)\r\n";  // Leq(m) added last on 2026-12-18, so older sheets keep their columns
    char share[16];
    std::snprintf(share, sizeof share, "%d", (int)std::floor(an.dialogShare * 100 + 0.5));
    o << csvField(info.mixName) << ',' << csvField(info.dateTime) << ',' << csvField(info.version) << ','
      << (an.channels == 6 ? "5.1" : "Stereo") << ',' << csvField(tg.name) << ',' << measureName(info.measureMode)
      << ',' << (tc ? slotTime(an.firstSlot, 2, info.fps, info.startHour) : "") << ','
      << (tc ? slotTime(an.lastSlot + 1, 2, info.fps, info.startHour) : "") << ',' << duration(an.measuredSlots) << ','
      << valueOrEmpty(an.integrated) << ',' << valueOrEmpty(an.dialog) << ',' << (an.measuredSlots > 0 ? share : "")
      << ',' << (an.range >= 0 ? fixed1(an.range) : "") << ','
      << (an.truePeakMax > 0 ? fixed1(toDb(an.truePeakMax)) : "") << ',' << valueOrEmpty(an.momentaryMax) << ','
      << valueOrEmpty(an.shortTermMax) << ',' << lightName(spec.overall) << ',' << outliers << ','
      << (an.leqm > -100 ? fixed1(an.leqm) : "") << "\r\n";
    return o.str();
}

// One row per second of the measured range: momentary (the mean of the second's 400 ms blocks), short-term (the 3 s
// window at the end of the second), the highest true peak in the second, and whether dialog was heard in most of it.
std::string timelineCsv(const Analyzer& an, const ReportInfo& info) {
    std::ostringstream o;
    o << "Time,Momentary (LUFS),Short-term (LUFS),True peak (dBTP),Dialog,Leq(m) (dB)\r\n";
    if (an.lastSlot < an.firstSlot)
        return o.str();
    const long long first = std::max(an.firstSlot, an.lastSlot - Analyzer::kSlots + 1);
    const long long start = (long long)std::floor(first / 10.0) * 10;  // whole seconds
    for (long long s0 = start; s0 <= an.lastSlot; s0 += 10) {
        double sum = 0, cnt = 0, st = 0, tp = 0, leq = 0;
        int used = 0, dialog = 0;
        for (long long s = s0; s < s0 + 10; s++) {
            const auto r = an.slotAt(s);
            if (!r.used)
                continue;
            used++;
            dialog += r.dialog ? 1 : 0;
            if (r.momentary > 0) {
                sum += r.momentary;
                cnt++;
            }
            if (r.shortTerm > 0)
                st = r.shortTerm;
            tp = std::max(tp, r.truePeak);
            leq += r.leqm;  // Leq(m) of the second: the mean of its slots
        }
        if (used == 0)
            continue;
        o << slotTime(s0, info.measureMode, info.fps, info.startHour) << ','
          << valueOrEmpty(cnt > 0 ? toLufs(sum / cnt) : -200) << ',' << valueOrEmpty(toLufs(st)) << ','
          << (tp > 0 ? fixed1(toDb(tp)) : "") << ',' << (dialog * 2 > used ? 1 : 0) << ','
          << (leq > 0 ? fixed1(LeqM::toDb(leq / used)) : "") << "\r\n";
    }
    return o.str();
}

// =====================================================================================================================
//  PDF writer
// =====================================================================================================================

namespace {

// a color as 0xRRGGBB
using Rgb = unsigned;

// Helvetica's character widths (1/1000 of the font size, from the standard Adobe metrics) for ASCII 32..126. Only
// used to right-align and wrap text, so the bold face uses them too, a little wider.
const short kHelvetica[95] = {278,  278, 355, 556, 556, 889, 667, 191, 333, 333, 389, 584, 278, 333, 278, 278,
                              556,  556, 556, 556, 556, 556, 556, 556, 556, 556, 278, 278, 584, 584, 584, 556,
                              1015, 667, 667, 722, 722, 667, 611, 778, 722, 278, 500, 667, 556, 833, 722, 778,
                              667,  778, 722, 667, 611, 722, 667, 944, 667, 667, 611, 278, 278, 278, 469, 556,
                              333,  556, 556, 500, 556, 556, 278, 556, 556, 222, 222, 500, 222, 833, 556, 556,
                              556,  556, 333, 500, 278, 556, 500, 722, 500, 500, 500, 334, 260, 334, 584};

// UTF-8 to the PDF's WinAnsi encoding (the standard fonts use it). Latin-1 maps one to one; the few other signs the
// report uses are mapped by hand; anything else becomes "?". Then ( ) and \ are escaped for a PDF string.
std::string winAnsi(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = (unsigned char)s[i];
        unsigned cp = c;
        int len = 1;
        if (c >= 0xF0 && i + 3 < s.size() + 0) {
            cp = ((c & 7u) << 18) | ((s[i + 1] & 63u) << 12) | ((s[i + 2] & 63u) << 6) | (s[i + 3] & 63u);
            len = 4;
        } else if (c >= 0xE0 && i + 2 < s.size()) {
            cp = ((c & 15u) << 12) | ((s[i + 1] & 63u) << 6) | (s[i + 2] & 63u);
            len = 3;
        } else if (c >= 0xC0 && i + 1 < s.size()) {
            cp = ((c & 31u) << 6) | (s[i + 1] & 63u);
            len = 2;
        }
        i += (size_t)len;
        unsigned char b;
        if (cp < 0x80 || (cp >= 0xA0 && cp <= 0xFF))
            b = (unsigned char)cp;
        else if (cp == 0x2013)
            b = 0x96;  // en dash
        else if (cp == 0x2014)
            b = 0x97;  // em dash
        else if (cp == 0x2026)
            b = 0x85;  // ellipsis
        else if (cp == 0x2022)
            b = 0x95;  // bullet
        else
            b = '?';
        if (b == '(' || b == ')' || b == '\\')
            out += '\\';
        out += (char)b;
    }
    return out;
}

// the width of a text in points (an estimate for the non-ASCII signs)
double textWidth(const std::string& s, double size, bool bold) {
    double w = 0;
    for (size_t i = 0; i < s.size(); i++) {
        const unsigned char c = (unsigned char)s[i];
        if ((c & 0xC0) == 0x80)
            continue;  // a UTF-8 continuation byte
        w += c >= 32 && c <= 126 ? kHelvetica[c - 32] : 556;
    }
    return w * size / 1000 * (bold ? 1.06 : 1.0);
}

// One A4 page (595 x 842 points). Positions are given from the top left, as on screen; the page turns them into the
// PDF's bottom-left coordinates. Text positions are the baseline.
struct Page {
    static constexpr double W = 595, H = 842;
    std::string ops;

    static std::string n(double v) {
        char b[32];
        std::snprintf(b, sizeof b, "%.2f", v);
        return b;
    }

    void fill(Rgb c) {
        ops += n(((c >> 16) & 255) / 255.0) + " " + n(((c >> 8) & 255) / 255.0) + " " + n((c & 255) / 255.0) + " rg\n";
    }

    void stroke(Rgb c) {
        ops += n(((c >> 16) & 255) / 255.0) + " " + n(((c >> 8) & 255) / 255.0) + " " + n((c & 255) / 255.0) + " RG\n";
    }

    void text(double x, double y, double size, bool bold, Rgb c, const std::string& s) {
        fill(c);
        ops += "BT /" + std::string(bold ? "F2 " : "F1 ") + n(size) + " Tf " + n(x) + " " + n(H - y) + " Td (" +
               winAnsi(s) + ") Tj ET\n";
    }

    void textRight(double rx, double y, double size, bool bold, Rgb c, const std::string& s) {
        text(rx - textWidth(s, size, bold), y, size, bold, c, s);
    }

    void line(double x1, double y1, double x2, double y2, double w, Rgb c) {
        stroke(c);
        ops += n(w) + " w " + n(x1) + " " + n(H - y1) + " m " + n(x2) + " " + n(H - y2) + " l S\n";
    }

    void rect(double x, double y, double w, double h, Rgb c) {
        fill(c);
        ops += n(x) + " " + n(H - y - h) + " " + n(w) + " " + n(h) + " re f\n";
    }

    void frame(double x, double y, double w, double h, double lw, Rgb c) {
        stroke(c);
        ops += n(lw) + " w " + n(x) + " " + n(H - y - h) + " " + n(w) + " " + n(h) + " re S\n";
    }

    // a filled circle, from four Bezier curves
    void disc(double cx, double cy, double r, Rgb c) {
        fill(c);
        const double k = 0.5523 * r, y = H - cy;
        ops += n(cx + r) + " " + n(y) + " m " + n(cx + r) + " " + n(y + k) + " " + n(cx + k) + " " + n(y + r) + " " +
               n(cx) + " " + n(y + r) + " c " + n(cx - k) + " " + n(y + r) + " " + n(cx - r) + " " + n(y + k) + " " +
               n(cx - r) + " " + n(y) + " c " + n(cx - r) + " " + n(y - k) + " " + n(cx - k) + " " + n(y - r) + " " +
               n(cx) + " " + n(y - r) + " c " + n(cx + k) + " " + n(y - r) + " " + n(cx + r) + " " + n(y - k) + " " +
               n(cx + r) + " " + n(y) + " c f\n";
    }

    // a filled polygon (x, y pairs)
    void polygon(const std::vector<double>& p, Rgb c) {
        if (p.size() < 6)
            return;
        fill(c);
        ops += n(p[0]) + " " + n(H - p[1]) + " m ";
        for (size_t i = 2; i + 1 < p.size(); i += 2)
            ops += n(p[i]) + " " + n(H - p[i + 1]) + " l ";
        ops += "h f\n";
    }

    // word-wrapped text from x within width w; returns the y below the last line
    double wrapped(double x, double y, double w, double size, Rgb c, const std::string& s, double lead) {
        std::string lineText, word;
        std::istringstream in(s);
        while (in >> word) {
            const std::string t = lineText.empty() ? word : lineText + " " + word;
            if (!lineText.empty() && textWidth(t, size, false) > w) {
                text(x, y, size, false, c, lineText);
                y += lead;
                lineText = word;
            } else
                lineText = t;
        }
        if (!lineText.empty()) {
            text(x, y, size, false, c, lineText);
            y += lead;
        }
        return y;
    }
};

// the PDF file around the pages: catalog, page tree, the two fonts, one page and one content stream per page, the info
// dictionary, the cross-reference table and the trailer
std::string writePdf(const std::vector<Page>& pages, const std::string& title) {
    std::string out = "%PDF-1.4\n%\xe2\xe3\xcf\xd3\n";
    std::vector<size_t> offsets;
    auto obj = [&](const std::string& body) {
        offsets.push_back(out.size());
        out += std::to_string(offsets.size()) + " 0 obj\n" + body + "\nendobj\n";
    };
    const int np = (int)pages.size();
    // 1 catalog, 2 pages, 3 and 4 fonts, 5 info, then page k at 6 + 2k, its content at 7 + 2k
    obj("<< /Type /Catalog /Pages 2 0 R >>");
    std::string kids;
    for (int k = 0; k < np; k++)
        kids += std::to_string(6 + 2 * k) + " 0 R ";
    obj("<< /Type /Pages /Kids [" + kids + "] /Count " + std::to_string(np) + " >>");
    obj("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>");
    obj("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica-Bold /Encoding /WinAnsiEncoding >>");
    obj("<< /Title (" + winAnsi(title) + ") /Producer (Binocular by dmajorsound) >>");
    for (int k = 0; k < np; k++) {
        obj("<< /Type /Page /Parent 2 0 R /MediaBox [0 0 595 842] /Resources << /Font << /F1 3 0 R /F2 4 0 R >> >> "
            "/Contents " +
            std::to_string(7 + 2 * k) + " 0 R >>");
        obj("<< /Length " + std::to_string(pages[(size_t)k].ops.size()) + " >>\nstream\n" + pages[(size_t)k].ops +
            "endstream");
    }
    const size_t xref = out.size();
    out += "xref\n0 " + std::to_string(offsets.size() + 1) + "\n0000000000 65535 f \n";
    for (size_t o : offsets) {
        char b[24];
        std::snprintf(b, sizeof b, "%010zu 00000 n \n", o);
        out += b;
    }
    out += "trailer\n<< /Size " + std::to_string(offsets.size() + 1) + " /Root 1 0 R /Info 5 0 R >>\nstartxref\n" +
           std::to_string(xref) + "\n%%EOF\n";
    return out;
}

}  // namespace

// =====================================================================================================================
//  PDF report
// =====================================================================================================================

// The layout, top to bottom: title and mix, where it was measured, the target and the overall result, the spec check
// (target against measured, one traffic light per row), all values, the whole-mix graph with its outlier markers, the
// list of outliers (continued on further pages when long), and on every page the footer of all dmajorsound tools.
// White page, thin lines, the colors of the window's light theme, and every light also written as a word (OK, Check,
// Fail), so a black-and-white print still says it.
std::string reportPdf(const Analyzer& an, const Target& tg, const ReportInfo& info) {
    // ---- colors: the window's light theme (Look.h), standard or colorblind-safe
    const Rgb text = 0x1A1A1A, muted = 0x5C5C5C, dim = 0x8A8A8A, line = 0xD9D9D9, grid = 0xEDEDED;
    const Rgb green = info.colorblind ? 0x0072B2 : 0x1F9D63, amber = info.colorblind ? 0x9C8200 : 0xD48C28,
              red = info.colorblind ? 0xC04A00 : 0xD64848, blue = info.colorblind ? 0xA0507F : 0x3880C4;
    auto lightColour = [&](Light l) {
        return l == Light::green ? green : l == Light::amber ? amber : l == Light::red ? red : dim;
    };
    auto mixColour = [](Rgb a, Rgb b, double t) {  // a toward b, t 0..1
        auto ch = [&](int s) {
            return (Rgb)std::floor(((a >> s) & 255) * (1 - t) + ((b >> s) & 255) * t + 0.5) << s;
        };
        return ch(16) | ch(8) | ch(0);
    };
    const double L = 48, R = 547, W = R - L;

    const SpecResult spec = checkSpec(an, tg);
    int outlierTotal = 0;
    const std::vector<Outlier> outliers = findOutliers(an, tg, &outlierTotal);
    const bool tc = info.measureMode == 2;
    const bool has = an.lastSlot >= an.firstSlot;

    std::vector<Page> pages(1);
    Page* pg = &pages[0];
    double y = 0;

    // ---- title, mix, where it comes from
    pg->text(L, 62, 22, true, text, "Loudness report");
    pg->text(L, 84, 13, true, text, info.mixName);
    {
        char sr[32];
        std::snprintf(sr, sizeof sr, "%g kHz", an.sampleRate / 1000);
        std::string meta = info.dateTime + "  \xc2\xb7  Binocular " + info.version + "  \xc2\xb7  " +
                           (an.channels == 6 ? "5.1" : "Stereo") + "  \xc2\xb7  " + sr;
        if (!info.host.empty())
            meta += "  \xc2\xb7  " + info.host;
        pg->text(L, 100, 8.5, false, muted, meta);
    }
    pg->line(L, 112, R, 112, 0.5, line);

    // ---- target and the overall result
    pg->text(L, 134, 7.5, true, dim, "TARGET");
    pg->text(L, 150, 13, true, text, tg.name);
    pg->text(L, 165, 8.5, false, muted, tg.note);
    {
        const Rgb c = lightColour(spec.overall);
        const std::string word = spec.overall == Light::none ? "Not measured" : lightName(spec.overall);
        pg->textRight(R, 134, 7.5, true, dim, "RESULT");
        pg->textRight(R, 152, 16, true, c, word);
        pg->disc(R - textWidth(word, 16, true) - 10, 146.5, 4.5, c);
    }
    pg->line(L, 178, R, 178, 0.5, line);

    // ---- the spec check: one row per rule
    const double cx[5] = {L + 14, L + 132, L + 232, L + 318, L + 384};
    y = 196;
    const char* heads[5] = {"CHECK", "TARGET", "MEASURED", "DIFFERENCE", "NOTE"};
    for (int k = 0; k < 5; k++)
        pg->text(cx[k], y, 7, true, dim, heads[k]);
    y += 8;
    for (const auto& r : spec.rows) {
        const double by = y + 15;
        pg->disc(L + 4, by - 3, 3.6, lightColour(r.light));
        pg->text(cx[0], by, 9.5, true, text, r.label);
        pg->text(cx[1], by, 9.5, false, muted, r.want);
        pg->text(cx[2], by, 9.5, true, r.got == "--" ? dim : text, r.got);
        pg->text(cx[3], by, 9.5, false, muted, r.diff);
        const double ny =
            pg->wrapped(cx[4], by, R - cx[4], 8.5, muted,
                        r.light == Light::none ? r.note : std::string(lightName(r.light)) + ": " + r.note, 11);
        y = std::max(by + 8, ny - 3);
        pg->line(L, y, R, y, 0.4, grid);
    }

    // ---- all values
    y += 22;
    pg->text(L, y, 7.5, true, dim, "ALL VALUES");
    y += 6;
    {
        char share[24];
        std::snprintf(share, sizeof share, "%d %%", (int)std::floor(an.dialogShare * 100 + 0.5));
        auto v = [](double x, const char* unit) {
            return x > -70 ? fixed1(x) + " " + unit : std::string("--");
        };
        const std::vector<std::pair<std::string, std::string>> vals = {
            {"Integrated", v(an.integrated, "LUFS")},
            {"Dialog-gated", v(an.dialog, "LUFS")},
            {"Dialog found", an.measuredSlots > 0 ? std::string(share) + " of the time" : std::string("--")},
            {"Loudness range", an.range >= 0 ? fixed1(an.range) + " LU" : std::string("--")},
            {"True peak max", an.truePeakMax > 0 ? fixed1(toDb(an.truePeakMax)) + " dBTP" : std::string("--")},
            {"Max momentary", v(an.momentaryMax, "LUFS")},
            {"Max short-term", v(an.shortTermMax, "LUFS")},
            {"Measured", duration(an.measuredSlots) + " (" + measureName(info.measureMode) + ")"},
            // Leq(m) after ISO 21727 (2026-12-18), on every report: a cinema delivery may ask for it next to LUFS
            {"Leq(m)", an.leqm > -100 ? fixed1(an.leqm) + " dB" : std::string("--")},
        };
        // two columns
        const size_t half = (vals.size() + 1) / 2;
        for (size_t k = 0; k < vals.size(); k++) {
            const double x = k < half ? L : L + W / 2, ry = y + 15 + (double)(k % half) * 16;
            pg->text(x, ry, 9.5, false, muted, vals[k].first);
            pg->text(x + 100, ry, 9.5, true, vals[k].second == "--" ? dim : text, vals[k].second);
        }
        y += 15 + (double)half * 16;
        if (tc && has) {
            pg->text(L, y, 9.5, false, muted, "Timecode");
            pg->text(L + 100, y, 9.5, true, text,
                     slotTime(an.firstSlot, 2, info.fps, info.startHour) + "  \xe2\x80\x93  " +
                         slotTime(an.lastSlot + 1, 2, info.fps, info.startHour));
            y += 16;
        }
    }

    // ---- the whole mix: loudness over time, the target band, the integrated line, the outlier markers
    y += 14;
    pg->text(L, y, 7.5, true, dim, "LOUDNESS OVER THE WHOLE MIX");
    {
        // the legend, right
        double lx = R;
        auto legend = [&](Rgb c, const std::string& s, bool tri) {
            lx -= textWidth(s, 7.5, false);
            pg->text(lx, y, 7.5, false, muted, s);
            lx -= 9;
            if (tri)
                pg->polygon({lx, y - 6, lx + 6, y - 6, lx + 3, y}, c);
            else
                pg->rect(lx, y - 4, 6, 2, c);
            lx -= 12;
        };
        legend(amber, "Loud moment", true);
        if (tg.maxShort != 0)
            legend(0xE5603A, "Short-term over max", true);
        legend(red, "True peak over", true);
        legend(text, "Integrated", false);
        if (tg.leqMax == 0)  // cinema has no LUFS target line (2026-12-18)
            legend(green, "Target", false);
    }
    const double gx0 = L + 28, gx1 = R, gy0 = y + 18, gy1 = gy0 + 170, gw = gx1 - gx0, gh = gy1 - gy0;
    long long first = 0, last = -1;
    const std::vector<MixColumn> cols = mixColumns(an, 480, first, last);
    // the scale: as the window at 32 LU (the target at 80 % of the height), raised in steps of 5 LU when the mix gets
    // louder than its top, so a loud passage is never cut off in the report
    double hi = tg.lufs + 6;
    for (const auto& c : cols)
        while (c.lufs > hi - 1 && hi < 10)
            hi += 5;
    const double lo = hi - 32;
    auto map = [&](double v) {
        return gy1 - gh * std::clamp((v - lo) / (hi - lo), 0.0, 1.0);
    };
    // cinema (2026-12-18): Leq(m) decides, so no LUFS target band or line and every moment in green, as in the window
    const bool cinema = tg.leqMax != 0;
    const double tol = cinema ? 99.0 : tg.tol;
    if (!cinema)
        pg->rect(gx0, map(tg.lufs + tg.tol), gw, std::max(0.6, map(tg.lufs - tg.tol) - map(tg.lufs + tg.tol)),
                 mixColour(0xFFFFFF, green, 0.14));
    for (double v = std::ceil(lo / 5) * 5; v <= hi; v += 5) {
        pg->line(gx0, map(v), gx1, map(v), 0.4, grid);
        pg->textRight(gx0 - 5, map(v) + 2.5, 7, false, dim, std::to_string((int)v));
    }
    if (!cols.empty()) {
        // the loudness: filled softly, the line on top in the color of each moment, as in the window
        const double cw = gw / cols.size();
        for (size_t k = 0; k < cols.size(); k++) {
            const double v = cols[k].lufs;
            if (v <= -70)
                continue;
            const double d = v - tg.lufs;
            const Rgb c = d > tol + 2 ? red : d > tol ? amber : d < -(tol + 6) ? blue : green;
            const double x0 = gx0 + k * cw, yv = map(v);
            pg->rect(x0, yv, cw + 0.3, gy1 - yv, mixColour(0xFFFFFF, c, 0.22));
            // the line from the middle of the column before (a gap starts a new line)
            const bool joined = k > 0 && cols[k - 1].lufs > -70;
            const double xp = joined ? x0 - cw / 2 : x0, yp = joined ? map(cols[k - 1].lufs) : yv;
            pg->line(xp, yp, x0 + cw / 2, yv, 1.0, c);
        }
        if (!cinema)
            pg->line(gx0, map(tg.lufs), gx1, map(tg.lufs), 1, green);  // the target over the fill
        if (an.integrated > lo && an.integrated < hi)
            pg->line(gx0, map(an.integrated), gx1, map(an.integrated), 0.6, text);
        // the markers above the graph, at the start of each outlier
        const double n = (double)(last - first + 1);
        for (const auto& o : outliers) {
            const double mx = gx0 + gw * (double)(o.firstSlot - first) / n;
            const Rgb c = o.kind == OutlierKind::truePeak ? red : o.kind == OutlierKind::shortTerm ? 0xE5603A : amber;
            const double my = gy0 + 1 + (o.kind == OutlierKind::truePeak ? 0 : 7);
            pg->polygon({mx - 3, my, mx + 3, my, mx, my + 5}, c);
        }
        // time axis: start, middle, end
        pg->text(gx0, gy1 + 11, 7, false, dim, slotTime(first, info.measureMode, info.fps, info.startHour));
        const std::string mid = slotTime((first + last + 1) / 2, info.measureMode, info.fps, info.startHour);
        pg->text(gx0 + gw / 2 - textWidth(mid, 7, false) / 2, gy1 + 11, 7, false, dim, mid);
        pg->textRight(gx1, gy1 + 11, 7, false, dim, slotTime(last + 1, info.measureMode, info.fps, info.startHour));
    } else {
        if (!cinema)
            pg->line(gx0, map(tg.lufs), gx1, map(tg.lufs), 1, green);
        pg->text(gx0 + 10, gy0 + gh / 2, 9, false, dim, "Nothing measured yet.");
    }
    pg->frame(gx0, gy0, gw, gh, 0.5, line);
    y = gy1 + 34;

    // ---- the outliers, one line each; more pages when the list is long
    pg->text(L, y, 7.5, true, dim, "OUTLIERS");
    {
        char b[96];
        std::snprintf(b, sizeof b, "%d found", outlierTotal);
        pg->text(L + 60, y, 7.5, false, muted,
                 outlierTotal > (int)outliers.size()
                     ? std::string(b) + ", the first " + std::to_string(outliers.size()) + " listed"
                     : std::string(b));
    }
    y += 4;
    {
        char rule[200];
        std::snprintf(rule, sizeof rule,
                      "True peak over %d dBTP%s; loud moment: short-term more than %.0f LU above the integrated "
                      "loudness (Binocular's own rule). Gaps up to 1 s are bridged.",
                      tg.peak, tg.maxShort != 0 ? (", short-term over " + fixed1(tg.maxShort) + " LUFS").c_str() : "",
                      kLoudOutlierLu);
        y = pg->wrapped(L, y + 12, W, 8, muted, rule, 10.5);
    }
    if (outliers.empty())
        pg->text(L, y + 8, 9.5, false, dim, has ? "None." : "Nothing measured yet.");
    y += 4;
    for (const auto& o : outliers) {
        if (y > 756) {  // a new page, the list continues with its header
            pages.emplace_back();
            pg = &pages.back();
            pg->text(L, 62, 7.5, true, dim, "OUTLIERS (CONTINUED)");
            y = 70;
        }
        y += 14;
        const std::string from = slotTime(o.firstSlot, info.measureMode, info.fps, info.startHour);
        const std::string to = slotTime(o.lastSlot + 1, info.measureMode, info.fps, info.startHour);
        const Rgb c = o.kind == OutlierKind::truePeak ? red : o.kind == OutlierKind::shortTerm ? 0xE5603A : amber;
        pg->polygon({L, y - 7, L + 6, y - 7, L + 3, y - 2}, c);
        // the time it lasts, so a short peak that starts and ends within one second still reads clearly
        char len[24];
        std::snprintf(len, sizeof len, "%.1f s", (o.lastSlot + 1 - o.firstSlot) / 10.0);
        pg->text(L + 12, y, 9, false, text, from + "  \xe2\x80\x93  " + to);
        pg->text(L + 190, y, 9, false, muted, len);
        pg->text(L + 240, y, 9, false, muted, kindName(o.kind));
        pg->text(L + 390, y, 9, true, text,
                 fixed1(o.worst) + (o.kind == OutlierKind::truePeak ? " dBTP" : " LUFS") + " max");
    }

    // ---- on every page: the honest note on the dialog detector (page 1) and the footer of all dmajorsound tools
    pages[0].wrapped(L, 784, W, 7.5, dim,
                     "Dialog detection is Binocular's own, not Dolby Dialogue Intelligence. Loudness after ITU-R "
                     "BS.1770 / EBU R 128. For a delivery, confirm the values with the meter the distributor asks for.",
                     9.5);
    for (size_t k = 0; k < pages.size(); k++) {
        Page& p = pages[k];
        p.line(L, 806, R, 806, 0.5, line);
        p.text(L, 820, 7.5, false, muted, "V " + info.version + " - developed with AI assistance");
        p.textRight(R, 820, 7.5, false, muted, "dmajorsound.com");
        if (pages.size() > 1) {
            const std::string pn = std::to_string(k + 1) + " / " + std::to_string(pages.size());
            p.text(Page::W / 2 - textWidth(pn, 7.5, false) / 2, 820, 7.5, false, dim, pn);
        }
    }
    return writePdf(pages, "Loudness report - " + info.mixName);
}

}  // namespace bn
