// =====================================================================================================================
//  Binocular - ReportPdf.cpp
//
//  The loudness report as a PDF, top to bottom: title and mix, where it was measured, the target and the overall
//  result, the spec check (target against measured, one traffic light per row), all values, the whole-mix graph with
//  its outlier markers, the list of outliers (continued on further pages when long), and on every page the footer of
//  all dmajorsound tools.
//
//  White page, thin lines, the colors of the window's light theme, and every light also written as a word (OK, Check,
//  Fail), so a black-and-white print still says it.
//
//  2026-12-16, Bernd's wish for a loudness report (see Report.h for why it is built this way). 2026-12-23: a class with
//  one function per part of the page instead of one function of 250 lines (Bernd's wish for readable code).
// =====================================================================================================================

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>
#include "PdfPage.h"
#include "Report.h"
#include "ShownLoudness.h"
#include "SpecCheck.h"

namespace bn {

namespace {

const char* const kDot = "  \xc2\xb7  ";       // "·" between two facts
const char* const kDash = "  \xe2\x80\x93  ";  // "–" between start and end

const char* kindName(OutlierKind k) {
    return k == OutlierKind::truePeak    ? "True peak over the limit"
           : k == OutlierKind::shortTerm ? "Short-term over the maximum"
                                         : "Loud moment";
}

// a toward b, t 0..1
Rgb mixColour(Rgb a, Rgb b, double t) {
    const auto channel = [&](int shift) {
        return (Rgb)std::floor(((a >> shift) & 255) * (1 - t) + ((b >> shift) & 255) * t + 0.5) << shift;
    };
    return channel(16) | channel(8) | channel(0);
}

// the colors of the window's light theme (Look.h), standard or colorblind-safe
struct Palette {
    Rgb text = 0x1A1A1A, muted = 0x5C5C5C, dim = 0x8A8A8A, line = 0xD9D9D9, grid = 0xEDEDED;
    Rgb green = 0x1F9D63, amber = 0xD48C28, red = 0xD64848, blue = 0x3880C4;
    Rgb orange = 0xE5603A;  // short-term over its maximum

    explicit Palette(bool colorblind) {
        if (colorblind) {
            green = 0x0072B2;
            amber = 0x9C8200;
            red = 0xC04A00;
            blue = 0xA0507F;
        }
    }

    Rgb of(Light l) const {
        return l == Light::green ? green : l == Light::amber ? amber : l == Light::red ? red : dim;
    }

    Rgb of(OutlierKind k) const {
        return k == OutlierKind::truePeak ? red : k == OutlierKind::shortTerm ? orange : amber;
    }
};

class PdfReport {
public:
    PdfReport(const Analyzer& analyzer, const Target& target, const ReportInfo& reportInfo)
        : an(analyzer), tg(target), info(reportInfo), col(reportInfo.colorblind), spec(checkSpec(analyzer, target)),
          outliers(findOutliers(analyzer, target, &outlierTotal)), shown(shownLoudness(analyzer, target)) {}

    std::string write() {
        title();
        result();
        specCheck();
        allValues();
        wholeMix();
        outlierList();
        footers();
        return writePdf(pages, "Loudness report - " + info.mixName);
    }

private:
    static constexpr double L = 48, R = 547, W = R - L;  // the margins and the width between them

    // the part of the page the whole-mix graph takes, and its loudness scale
    struct Graph {
        double x0, x1, y0, y1;
        double low, high;

        double width() const { return x1 - x0; }

        double height() const { return y1 - y0; }

        double y(double level) const { return y1 - height() * std::clamp((level - low) / (high - low), 0.0, 1.0); }
    };

    PdfPage& page() { return pages.back(); }

    // a small grey heading in capitals
    void heading(double x, const std::string& s) { page().text(x, y, 7.5, true, col.dim, s); }

    std::string timeOf(long long slot) const { return slotTime(slot, info.measureMode, info.fps, info.startHour); }

    void title();
    void result();
    void specCheck();
    void allValues();
    void wholeMix();
    void legend();
    void curve(const Graph& g, const std::vector<MixColumn>& cols);
    void outlierList();
    void footers();

    const Analyzer& an;
    const Target& tg;
    const ReportInfo& info;
    const Palette col;
    const SpecResult spec;
    int outlierTotal = 0;  // before the list was cut to kMaxOutliers (declared before the list: it is filled with it)
    const std::vector<Outlier> outliers;

    // the readings in the measure of the target: LUFS, for cinema dB Leq(m) (2026-12-25), as in the window
    const ShownLoudness shown;

    std::vector<PdfPage> pages{1};
    double y = 0;  // how far down the page is written
};

// title, mix, where it comes from
void PdfReport::title() {
    page().text(L, 62, 22, true, col.text, "Loudness report");
    page().text(L, 84, 13, true, col.text, info.mixName);

    char rate[32];
    std::snprintf(rate, sizeof rate, "%g kHz", an.sampleRate / 1000);
    std::string meta = info.dateTime + kDot + "Binocular " + info.version + kDot + formatName(an) + kDot + rate;
    if (!info.host.empty())
        meta += kDot + info.host;
    page().text(L, 100, 8.5, false, col.muted, meta);
    page().line(L, 112, R, 112, 0.5, col.line);
}

// the target and the overall result
void PdfReport::result() {
    y = 134;
    heading(L, "TARGET");
    page().text(L, 150, 13, true, col.text, tg.name);
    page().text(L, 165, 8.5, false, col.muted, tg.note);

    const Rgb c = col.of(spec.overall);
    const std::string word = spec.overall == Light::none ? "Not measured" : lightName(spec.overall);
    page().textRight(R, y, 7.5, true, col.dim, "RESULT");
    page().textRight(R, 152, 16, true, c, word);
    page().disc(R - PdfPage::textWidth(word, 16, true) - 10, 146.5, 4.5, c);
    page().line(L, 178, R, 178, 0.5, col.line);
}

// one row per rule
void PdfReport::specCheck() {
    static constexpr double x[5] = {L + 14, L + 132, L + 232, L + 318, L + 384};
    static const char* const heads[5] = {"CHECK", "TARGET", "MEASURED", "DIFFERENCE", "NOTE"};
    y = 196;
    for (int k = 0; k < 5; k++)
        page().text(x[k], y, 7, true, col.dim, heads[k]);
    y += 8;
    for (const auto& r : spec.rows) {
        const double base = y + 15;
        page().disc(L + 4, base - 3, 3.6, col.of(r.light));
        page().text(x[0], base, 9.5, true, col.text, r.label);
        page().text(x[1], base, 9.5, false, col.muted, r.want);
        page().text(x[2], base, 9.5, true, r.got == "--" ? col.dim : col.text, r.got);
        page().text(x[3], base, 9.5, false, col.muted, r.diff);
        const std::string note = r.light == Light::none ? r.note : std::string(lightName(r.light)) + ": " + r.note;
        const double below = page().wrapped(x[4], base, R - x[4], 8.5, col.muted, note, 11);
        y = std::max(base + 8, below - 3);
        page().line(L, y, R, y, 0.4, col.grid);
    }
}

void PdfReport::allValues() {
    const std::string none = "--";
    const auto loudness = [&](double v) {
        return shown.has(v) ? fixed1(v) + " " + shown.unit : none;
    };
    // The other measure, last: a cinema delivery may ask for Leq(m) next to LUFS (2026-12-18), and a trailer also goes
    // online, where its LUFS value counts (2026-12-25).
    const std::pair<std::string, std::string> other =
        shown.cinema ? std::pair{"Integrated", an.integrated > kAbsoluteGate ? fixed1(an.integrated) + " LUFS" : none}
                     : std::pair{"Leq(m)", an.leqm > kQuietestLeqm ? fixed1(an.leqm) + " dB" : none};
    const std::vector<std::pair<std::string, std::string>> values = {
        {shown.wholeName, loudness(shown.whole)},
        {shown.cinema ? "Dialog" : "Dialog-gated", loudness(shown.dialog)},
        {"Dialog found", an.measuredSlots > 0 ? std::to_string(dialogPercent(an)) + " % of the time" : none},
        {"Loudness range", an.range >= 0 ? fixed1(an.range) + " LU" : none},
        {"True peak max", an.truePeakMax > 0 ? fixed1(peakToDb(an.truePeakMax)) + " dBTP" : none},
        {"Max momentary", loudness(shown.momentaryMax)},
        {"Max short-term", loudness(shown.shortTermMax)},
        {"Measured", clockTime(an.measuredSlots / 10) + " (" + measureName(info.measureMode) + ")"},
        other,
    };

    y += 22;
    heading(L, "ALL VALUES");
    y += 21;

    // two columns
    const size_t half = (values.size() + 1) / 2;
    for (size_t k = 0; k < values.size(); k++) {
        const double x = k < half ? L : L + W / 2, base = y + (double)(k % half) * 16;
        page().text(x, base, 9.5, false, col.muted, values[k].first);
        page().text(x + 100, base, 9.5, true, values[k].second == none ? col.dim : col.text, values[k].second);
    }
    y += (double)half * 16;
    if (info.measureMode == 2 && an.hasSlots()) {
        page().text(L, y, 9.5, false, col.muted, "Timecode");
        page().text(L + 100, y, 9.5, true, col.text, timeOf(an.firstSlot) + kDash + timeOf(an.lastSlot + 1));
        y += 16;
    }
}

// the legend of the whole-mix graph, from the right margin to the left
void PdfReport::legend() {
    double x = R;
    const auto entry = [&](Rgb c, const std::string& s, bool triangle) {
        x -= PdfPage::textWidth(s, 7.5, false);
        page().text(x, y, 7.5, false, col.muted, s);
        x -= 9;
        if (triangle)
            page().polygon({x, y - 6, x + 6, y - 6, x + 3, y}, c);
        else
            page().rect(x, y - 4, 6, 2, c);
        x -= 12;
    };
    entry(col.amber, "Loud moment", true);
    if (tg.maxShort != 0)
        entry(col.orange, "Short-term over max", true);
    entry(col.red, "True peak over", true);
    entry(col.text, shown.wholeName, false);
    entry(col.green, shown.cinema ? "Limit" : "Target", false);
}

// the whole mix: loudness over time, the target band, the integrated line, the outlier markers
void PdfReport::wholeMix() {
    y += 14;
    heading(L, shown.cinema ? "Leq(m) OVER THE WHOLE MIX" : "LOUDNESS OVER THE WHOLE MIX");
    legend();

    long long first = 0, last = -1;
    const std::vector<MixColumn> cols = mixColumns(an, tg, 480, first, last);

    // the scale: as the window at 32 LU (the target at 80 % of the height), raised in steps of 5 LU when the mix gets
    // louder than its top, so a loud passage is never cut off in the report. Cinema (2026-12-25): the limit at two
    // thirds, as in the window.
    double high = shown.target + (shown.cinema ? 11 : 6);
    const double highest = shown.cinema ? 120 : 10;
    for (const auto& c : cols)
        while (c.level > high - 1 && high < highest)
            high += 5;
    const Graph g{L + 28, R, y + 18, y + 188, high - 32, high};

    const double bandTop = g.y(shown.target + tg.tol), bandBottom = g.y(shown.target - tg.tol);
    if (!shown.cinema)  // a limit has no tolerance around it
        page().rect(g.x0, bandTop, g.width(), std::max(0.6, bandBottom - bandTop),
                    mixColour(0xFFFFFF, col.green, 0.14));
    for (double v = std::ceil(g.low / 5) * 5; v <= g.high; v += 5) {
        page().line(g.x0, g.y(v), g.x1, g.y(v), 0.4, col.grid);
        page().textRight(g.x0 - 5, g.y(v) + 2.5, 7, false, col.dim, std::to_string((int)v));
    }
    if (!cols.empty())
        curve(g, cols);
    page().line(g.x0, g.y(shown.target), g.x1, g.y(shown.target), 1, col.green);  // the target over the fill

    if (cols.empty()) {
        page().text(g.x0 + 10, g.y0 + g.height() / 2, 9, false, col.dim, "Nothing measured yet.");
    } else {
        if (shown.whole > g.low && shown.whole < g.high)
            page().line(g.x0, g.y(shown.whole), g.x1, g.y(shown.whole), 0.6, col.text);

        // the markers above the graph, at the start of each outlier
        const double slots = (double)(last - first + 1);
        for (const auto& o : outliers) {
            const double x = g.x0 + g.width() * (double)(o.firstSlot - first) / slots;
            const double top = g.y0 + 1 + (o.kind == OutlierKind::truePeak ? 0 : 7);
            page().polygon({x - 3, top, x + 3, top, x, top + 5}, col.of(o.kind));
        }

        // time axis: start, middle, end
        const double base = g.y1 + 11;
        page().text(g.x0, base, 7, false, col.dim, timeOf(first));
        page().textCentred(g.x0 + g.width() / 2, base, 7, false, col.dim, timeOf((first + last + 1) / 2));
        page().textRight(g.x1, base, 7, false, col.dim, timeOf(last + 1));
    }
    page().frame(g.x0, g.y0, g.width(), g.height(), 0.5, col.line);
    y = g.y1 + 34;
}

// the loudness: filled softly, the line on top in the color of each moment, as in the window
void PdfReport::curve(const Graph& g, const std::vector<MixColumn>& cols) {
    // as BinocularEditor::loudnessColour in the window
    const auto colour = [&](double level) {
        const double d = level - shown.target;
        if (shown.cinema)
            return d > 0 ? col.amber : col.green;
        return d > tg.tol + 2 ? col.red : d > tg.tol ? col.amber : d < -(tg.tol + 6) ? col.blue : col.green;
    };
    const double w = g.width() / cols.size();
    for (size_t k = 0; k < cols.size(); k++) {
        const double v = cols[k].level;
        if (v <= kNoReading)
            continue;
        const Rgb c = colour(v);
        const double x = g.x0 + k * w, top = g.y(v);
        page().rect(x, top, w + 0.3, g.y1 - top, mixColour(0xFFFFFF, c, 0.22));

        // the line from the middle of the column before (a gap starts a new line)
        const bool joined = k > 0 && cols[k - 1].level > kNoReading;
        page().line(joined ? x - w / 2 : x, joined ? g.y(cols[k - 1].level) : top, x + w / 2, top, 1.0, c);
    }
}

// the outliers, one line each; more pages when the list is long
void PdfReport::outlierList() {
    heading(L, "OUTLIERS");
    std::string found = std::to_string(outlierTotal) + " found";
    if (outlierTotal > (int)outliers.size())
        found += ", the first " + std::to_string(outliers.size()) + " listed";
    page().text(L + 60, y, 7.5, false, col.muted, found);

    const std::string shortTermRule =
        tg.maxShort != 0 ? ", short-term over " + fixed1(tg.maxShort) + " LUFS" : std::string();
    const std::string rule = "True peak over " + std::to_string(tg.peak) + " dBTP" + shortTermRule +
                             "; loud moment: short-term more than " + std::to_string((int)kLoudOutlierLu) +
                             (shown.cinema ? " dB above the overall Leq(m)" : " LU above the integrated loudness") +
                             " (Binocular's own rule). Gaps up to 1 s are bridged.";
    y = page().wrapped(L, y + 16, W, 8, col.muted, rule, 10.5);
    if (outliers.empty())
        page().text(L, y + 8, 9.5, false, col.dim, an.hasSlots() ? "None." : "Nothing measured yet.");
    y += 4;

    for (const auto& o : outliers) {
        if (y > 756) {  // a new page, the list continues with its header
            pages.emplace_back();
            y = 62;
            heading(L, "OUTLIERS (CONTINUED)");
            y = 70;
        }
        y += 14;
        page().polygon({L, y - 7, L + 6, y - 7, L + 3, y - 2}, col.of(o.kind));
        page().text(L + 12, y, 9, false, col.text, timeOf(o.firstSlot) + kDash + timeOf(o.lastSlot + 1));
        // the time it lasts, so a short peak that starts and ends within one second still reads clearly
        page().text(L + 190, y, 9, false, col.muted, fixed1((o.lastSlot + 1 - o.firstSlot) / 10.0) + " s");
        page().text(L + 240, y, 9, false, col.muted, kindName(o.kind));
        page().text(L + 390, y, 9, true, col.text,
                    fixed1(o.worst) + " " + (o.kind == OutlierKind::truePeak ? "dBTP" : shown.unit) + " max");
    }
}

// the honest note on the dialog detector (page 1), and on every page the footer of all dmajorsound tools
void PdfReport::footers() {
    pages[0].wrapped(L, 784, W, 7.5, col.dim,
                     std::string("Dialog detection is Binocular's own, not Dolby Dialogue Intelligence. ") +
                         (shown.cinema ? "Leq(m) after ISO 21727; momentary (400 ms) and short-term (3 s) are the same "
                                         "level over the windows of ITU-R BS.1770."
                                       : "Loudness after ITU-R BS.1770 / EBU R 128.") +
                         " For a delivery, confirm the values with the meter the distributor asks for.",
                     9.5);
    for (size_t k = 0; k < pages.size(); k++) {
        PdfPage& p = pages[k];
        p.line(L, 806, R, 806, 0.5, col.line);
        p.text(L, 820, 7.5, false, col.muted, "V " + info.version + " - developed with AI assistance");
        p.textRight(R, 820, 7.5, false, col.muted, "dmajorsound.com");
        if (pages.size() > 1)
            p.textCentred(PdfPage::W / 2, 820, 7.5, false, col.dim,
                          std::to_string(k + 1) + " / " + std::to_string(pages.size()));
    }
}

}  // namespace

std::string reportPdf(const Analyzer& an, const Target& tg, const ReportInfo& info) {
    return PdfReport(an, tg, info).write();
}

}  // namespace bn
