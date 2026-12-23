// =====================================================================================================================
//  Binocular - Report.cpp
//
//  The loudness report as CSV: the summary (one row per mix) and the timeline (one row per second), and the file name.
//  The PDF is in ReportPdf.cpp.
//
//  2026-12-16, Bernd's wish for a loudness report (see Report.h for why it is built this way).
// =====================================================================================================================

#include "Report.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <sstream>
#include "SpecCheck.h"

namespace bn {

namespace {

// =====================================================================================================================
//  Helpers
// =====================================================================================================================

// a value with one decimal, or empty when there is none (a spreadsheet then shows an empty cell, not "-200")
std::string valueOrEmpty(double v) {
    return v > kAbsoluteGate ? fixed1(v) : std::string();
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

}  // namespace

const char* measureName(int measureMode) {
    return measureMode == 0 ? "Always" : measureMode == 2 ? "Timecode" : "Playback";
}

// (2026-12-23, a bug of 1.6.0: a 7.1 mix was called "Stereo", the name had not grown along with the 7.1 support)
const char* formatName(const Analyzer& an) {
    return an.channels == 8 ? "7.1" : an.channels == 6 ? "5.1" : "Stereo";
}

int dialogPercent(const Analyzer& an) {
    return (int)std::floor(an.dialogShare * 100 + 0.5);
}

// only letters, digits, spaces, - and _, without doubled or trailing spaces
std::string reportFileStem(const std::string& mixName) {
    std::string s;
    for (unsigned char c : mixName) {
        const bool keep = std::isalnum(c) || c == ' ' || c == '-' || c == '_';
        s += keep ? (char)c : ' ';
    }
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
    const bool tc = info.measureMode == 2 && an.hasSlots();
    std::ostringstream o;
    o << "Mix,Date,Binocular,Format,Target,Measure,Start,End,Measured time,Integrated (LUFS),Dialog-gated (LUFS),"
         "Dialog share (%),Loudness range (LU),True peak max (dBTP),Max momentary (LUFS),Max short-term (LUFS),"
         "Result,Outliers,Leq(m) (dB)\r\n";  // Leq(m) added last on 2026-12-18, so older sheets keep their columns
    o << csvField(info.mixName) << ',' << csvField(info.dateTime) << ',' << csvField(info.version) << ','
      << formatName(an) << ',' << csvField(tg.name) << ',' << measureName(info.measureMode) << ','
      << (tc ? slotTime(an.firstSlot, 2, info.fps, info.startHour) : "") << ','
      << (tc ? slotTime(an.lastSlot + 1, 2, info.fps, info.startHour) : "") << ',' << clockTime(an.measuredSlots / 10)
      << ',' << valueOrEmpty(an.integrated) << ',' << valueOrEmpty(an.dialog) << ','
      << (an.measuredSlots > 0 ? std::to_string(dialogPercent(an)) : "") << ','
      << (an.range >= 0 ? fixed1(an.range) : "") << ',' << (an.truePeakMax > 0 ? fixed1(peakToDb(an.truePeakMax)) : "")
      << ',' << valueOrEmpty(an.momentaryMax) << ',' << valueOrEmpty(an.shortTermMax) << ',' << lightName(spec.overall)
      << ',' << outliers << ',' << (an.leqm > -100 ? fixed1(an.leqm) : "") << "\r\n";
    return o.str();
}

// One row per second of the measured range: momentary (the mean of the second's 400 ms blocks), short-term (the 3 s
// window at the end of the second), the highest true peak in the second, and whether dialog was heard in most of it.
std::string timelineCsv(const Analyzer& an, const ReportInfo& info) {
    std::ostringstream o;
    o << "Time,Momentary (LUFS),Short-term (LUFS),True peak (dBTP),Dialog,Leq(m) (dB)\r\n";
    if (!an.hasSlots())
        return o.str();
    const long long start = (long long)std::floor(an.firstKeptSlot() / 10.0) * 10;  // whole seconds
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
            tp = std::max(tp, (double)r.truePeak);
            leq += r.leqm;  // Leq(m) of the second: the mean of its slots
        }
        if (used == 0)
            continue;
        o << slotTime(s0, info.measureMode, info.fps, info.startHour) << ','
          << valueOrEmpty(energyToLufs(cnt > 0 ? sum / cnt : 0)) << ',' << valueOrEmpty(energyToLufs(st)) << ','
          << (tp > 0 ? fixed1(peakToDb(tp)) : "") << ',' << (dialog * 2 > used ? 1 : 0) << ','
          << (leq > 0 ? fixed1(LeqM::toDb(leq / used)) : "") << "\r\n";
    }
    return o.str();
}

}  // namespace bn
