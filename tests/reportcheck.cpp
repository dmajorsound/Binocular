// =====================================================================================================================
//  Binocular - tests/reportcheck.cpp
//
//  A check of the spec check, the outlier markers and the loudness report (2026-12-16, Bernd's wish for target
//  profiles, a whole-mix history and a report). A known signal goes through the analyzer; the test checks the
//  readings the report is made from, finds the outliers it must find, and writes the report files for a look.
//
//  The signal (stereo, 1 kHz sine on both sides, measured by timecode from 01:00:00:00 at 25 fps):
//    0 .. 120 s       -23 dBFS   (-23 LUFS, EBU Tech 3341 case 1)
//    60 .. 63 s       -8 dBFS    a loud passage: about 12 LU over the integrated loudness -> one "loud moment"
//    90.0 .. 90.2 s   -0.5 dBFS  a short peak over -1 dBTP -> one "true peak over"
//
//  Build and run (from the repository folder):
//    c++ -O2 -std=c++17 -DWDL_FFT_REALSIZE=8 -Isrc -Ithird_party/wdl tests/reportcheck.cpp src/Analyzer.cpp
//        src/SpecCheck.cpp src/Report.cpp third_party/wdl/fft.c -o reportcheck
//    ./reportcheck [folder for the files]
// =====================================================================================================================

#include <cmath>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>
#include "Analyzer.h"
#include "Report.h"
#include "SpecCheck.h"

static int failures = 0;

// one check: prints it, counts a failure
static void check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok)
        failures++;
}

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : ".";
    const double sr = 48000;

    // ---- the signal through the analyzer, by timecode (the DAW position follows the samples)
    bn::Settings st;
    st.measure = 2;
    bn::Analyzer a;
    a.prepare(sr, st);
    bn::Transport tr;
    tr.playing = true;
    const int bs = 480;
    std::vector<float> l(bs), r(bs);
    const long N = (long)(120 * sr);
    for (long p = 0; p < N; p += bs) {
        for (int i = 0; i < bs; i++) {
            const double t = (p + i) / sr;
            const double db = (t >= 90 && t < 90.2) ? -0.5 : (t >= 60 && t < 63) ? -8 : -23;
            l[(size_t)i] = r[(size_t)i] = (float)(std::pow(10, db / 20) * std::sin(2 * M_PI * 1000 * t));
        }
        const float* ch[2] = {l.data(), r.data()};
        tr.position = p / sr;
        a.process(ch, bs, st, tr);
    }
    // one more silent, stopped block: the last slot is finished and the values are computed
    tr.playing = false;
    std::fill(l.begin(), l.end(), 0.0f);
    std::fill(r.begin(), r.end(), 0.0f);
    const float* ch[2] = {l.data(), r.data()};
    a.process(ch, bs, st, tr);
    a.process(ch, bs, st, tr);

    // ---- the timeline the report reads
    check(a.firstSlot == 0 && a.lastSlot == 1199,
          "measured slots 0 .. 1199 (got " + std::to_string(a.firstSlot) + " .. " + std::to_string(a.lastSlot) + ")");
    const auto s300 = a.slotAt(629), s100 = a.slotAt(100), s452 = a.slotAt(901);
    check(s100.used && std::fabs(-0.691 + 10 * std::log10(s100.momentary) + 23) < 0.1, "slot at 10 s: -23 LUFS");
    check(s300.used && -0.691 + 10 * std::log10(s300.shortTerm) > -8.2, "slot at 63 s: short-term about -8 LUFS");
    check(20 * std::log10(s452.truePeak) > -1, "slot at 90.1 s: true peak over -1 dBTP");
    check(!a.slotAt(1200).used && !a.slotAt(-1).used, "slots outside the measurement read as not measured");

    // ---- the spec check against EBU R128
    const bn::Target& r128 = bn::kTargets[0];
    const bn::SpecResult sp = bn::checkSpec(a, r128);
    check(sp.rows.size() == 3, "R128: three rows (integrated, true peak, loudness range)");
    check(sp.rows[0].light == bn::Light::red, "R128: integrated " + sp.rows[0].got + " is red (too loud)");
    check(sp.rows[1].light == bn::Light::red, "R128: true peak " + sp.rows[1].got + " is red");
    check(sp.overall == bn::Light::red, "R128: overall red");

    // R128 s1 (short-form): a short-term maximum row, no loudness range row
    const bn::SpecResult s1 = bn::checkSpec(a, bn::kTargets[10]);
    bool hasMax = false, hasRange = false;
    for (const auto& row : s1.rows) {
        hasMax |= row.label == "Short-term max";
        hasRange |= row.label == "Loudness range";
    }
    check(hasMax && !hasRange, "R128 s1: short-term max row, no loudness range row");

    // ---- outliers
    int total = 0;
    const auto out = bn::findOutliers(a, r128, &total);
    int loud = 0, peak = 0;
    for (const auto& o : out) {
        std::printf("      outlier %d  %s - %s  %.1f\n", (int)o.kind, bn::slotTime(o.firstSlot, 2, 2, 1).c_str(),
                    bn::slotTime(o.lastSlot + 1, 2, 2, 1).c_str(), o.worst);
        loud += o.kind == bn::OutlierKind::loud;
        peak += o.kind == bn::OutlierKind::truePeak;
    }
    check(peak == 1, "one true peak outlier (got " + std::to_string(peak) + ")");
    check(loud == 1, "one loud moment (got " + std::to_string(loud) + ")");
    check(total == (int)out.size(), "nothing cut from the list");

    // ---- timecode text
    check(bn::slotTime(0, 2, 2, 1) == "01:00:00:00", "slot 0 at 25 fps from 01:00:00:00");
    check(bn::slotTime(901, 2, 2, 1) == "01:01:30:02", "slot 901 = 01:01:30:02");
    check(bn::slotTime(36005, 0, 2, 0) == "1:00:00", "measured time 1:00:00");

    // ---- the report files
    bn::ReportInfo info;
    info.mixName = "Test mix, v1";
    info.dateTime = "2026-12-16 21:48";
    info.version = "1.5.0";
    info.host = "reportcheck";
    info.measureMode = 2;
    info.fps = 2;
    info.startHour = 1;
    const std::string csv = bn::reportCsv(a, r128, info);
    check(csv.find("\"Test mix, v1\"") != std::string::npos, "CSV: the mix name is quoted (it has a comma)");
    check(csv.find("01:00:00:00,01:02:00:00") != std::string::npos, "CSV: start and end timecode");
    const std::string tl = bn::timelineCsv(a, info);
    int lines = 0;
    for (char c : tl)
        lines += c == '\n';
    check(lines == 121, "timeline CSV: header and 120 seconds (got " + std::to_string(lines) + " lines)");
    const std::string pdf = bn::reportPdf(a, r128, info);
    check(pdf.rfind("%PDF-1.4", 0) == 0 && pdf.find("%%EOF") != std::string::npos, "PDF: header and end");
    check(bn::reportFileStem("Dialog 2.0 / v3") == "Dialog 2 0 v3", "file name from the mix name");

    std::ofstream(dir + "/report.csv", std::ios::binary) << csv;
    std::ofstream(dir + "/timeline.csv", std::ios::binary) << tl;
    std::ofstream(dir + "/report.pdf", std::ios::binary) << pdf;
    // the same mix judged against Netflix (dialog-gated, no dialog in a sine) and R128 s1, for a look
    std::ofstream(dir + "/report-netflix.pdf", std::ios::binary) << bn::reportPdf(a, bn::kTargets[1], info);
    std::ofstream(dir + "/report-s1.pdf", std::ios::binary) << bn::reportPdf(a, bn::kTargets[10], info);

    std::printf("\n%s: %d failure(s)\n", failures ? "FAILED" : "passed", failures);
    return failures ? 1 : 0;
}
