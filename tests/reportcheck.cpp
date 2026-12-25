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
//  Leq(m) (2026-12-18, Bernd's wish for Leq(m) for cinema trailers):
//    - the M-weighting against every row of ISO 21727 Table 1 and its tolerance, at 44.1, 48 and 96 kHz (a sine
//      through the whole chain: upsampler, filter, square)
//    - the scale: a 2 kHz sine (M = 0 dB) at -20 dBFS on L and R reads 88.0 dB (85 for the reference level of each
//      channel, +3 for two channels); the same sine on one 5.1 surround alone reads 82.0 dB (surrounds count -3 dB)
//    - the cinema spec rows judge Leq(m), not LUFS
//
//  Build and run, from the repository root (needs the JUCE folder next to it, as the plug-in does):
//    cmake -S . -B build -DBN_MEASURE_TEST=ON && cmake --build build --config Release --target BinocularReportCheck
//    build/BinocularReportCheck [folder for the files]
// =====================================================================================================================

#include <cmath>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>
#include "Analyzer.h"
#include "Report.h"
#include "ShownLoudness.h"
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

    // the layout's name in the report (2026-12-23: 1.6.0 called a 7.1 mix "Stereo")
    for (const int channels : {2, 6, 8}) {
        bn::Settings layout;
        layout.surround = channels > 2;
        layout.sevenOne = channels == 8;
        bn::Analyzer mix;
        mix.prepare(sr, layout);
        const std::vector<const float*> silent((size_t)channels, l.data());
        mix.process(silent.data(), bs, layout, tr);
        const std::string name = channels == 8 ? "7.1" : channels == 6 ? "5.1" : "Stereo";
        check(bn::reportCsv(mix, r128, info).find("," + name + ",") != std::string::npos,
              "CSV: names the layout " + name);
    }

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

    // ---- Leq(m): the M-weighting against ISO 21727 Table 1 (frequency, gain dB, tolerance dB)
    {
        static const double table[21][3] = {
            {31.5, -35.5, 2.0}, {63, -29.5, 1.4},   {100, -25.4, 1.0},   {200, -19.4, 0.85},   {400, -13.4, 0.7},
            {800, -7.5, 0.55},  {1000, -5.6, 0.5},  {2000, 0.0, 0.5},    {3150, 3.4, 0.5},     {4000, 4.9, 0.5},
            {5000, 6.1, 0.5},   {6300, 6.6, 0.0},   {7100, 6.4, 0.2},    {8000, 5.8, 0.4},     {9000, 4.5, 0.6},
            {10000, 2.5, 0.8},  {12500, -5.6, 1.2}, {14000, -10.9, 1.4}, {16000, -17.3, 1.65}, {20000, -27.8, 2.0},
            {31500, -48.3, 2.8}};
        for (double rate : {44100.0, 48000.0, 96000.0}) {
            bn::LeqM m;
            m.prepare(rate, 2, true);
            double worst = 0, worstHz = 0;
            bool inside = true;
            for (const auto& row : table) {
                if (row[0] >= rate / 2)
                    continue;
                m.reset();
                double sum = 0, x[2] = {0, 0};
                long n = 0;
                for (long i = 0; i < (long)(rate * 1.5); i++) {
                    x[0] = std::sin(2 * M_PI * row[0] * i / rate);
                    const double p = m.process(x);
                    if (i > rate / 2) {
                        sum += p;
                        n++;
                    }
                }
                const double err = 10 * std::log10(sum / n / 0.5) - row[1];
                // 6.3 kHz has no tolerance in the table (it is where the curve is defined to peak): 0.05 dB of
                // rounding is allowed there
                if (std::fabs(err) > row[2] + 0.05)
                    inside = false;
                if (std::fabs(err) > std::fabs(worst)) {
                    worst = err;
                    worstHz = row[0];
                }
            }
            char b[160];
            std::snprintf(b, sizeof b, "M-weighting at %.1f kHz inside ISO 21727 Table 1 (worst %+.2f dB at %.0f Hz)",
                          rate / 1000, worst, worstHz);
            check(inside, b);
        }
    }

    // ---- Leq(m) through the analyzer: the scale and the channel weights
    {
        auto leqOf = [&](bool surround, int channel, double hz) {
            bn::Settings s2;
            s2.measure = 0;
            s2.surround = surround;
            bn::Analyzer an;
            an.prepare(sr, s2);
            bn::Transport t2;
            t2.playing = true;
            const int nch = surround ? 6 : 2;
            std::vector<std::vector<float>> buf((size_t)nch, std::vector<float>(bs, 0.0f));
            std::vector<const float*> chp((size_t)nch);
            for (int c = 0; c < nch; c++)
                chp[(size_t)c] = buf[(size_t)c].data();
            for (long p = 0; p < (long)(10 * sr); p += bs) {
                for (int i = 0; i < bs; i++) {
                    const float v = (float)(0.1 * std::sin(2 * M_PI * hz * (p + i) / sr));  // -20 dBFS
                    for (int c = 0; c < nch; c++)
                        buf[(size_t)c][(size_t)i] = (channel < 0 || c == channel) ? v : 0.0f;
                }
                an.process(chp.data(), bs, s2, t2);
            }
            an.process(chp.data(), bs, s2, t2);
            return an.leqm;
        };
        const double both = leqOf(false, -1, 2000), ls = leqOf(true, 4, 2000), c1k = leqOf(true, 2, 1000);
        char b[120];
        std::snprintf(b, sizeof b, "Leq(m): 2 kHz at -20 dBFS on L and R reads %.2f dB (want 88.0)", both);
        check(std::fabs(both - 88.01) < 0.15, b);
        std::snprintf(b, sizeof b, "Leq(m): 2 kHz at -20 dBFS on Ls alone reads %.2f dB (want 82.0)", ls);
        check(std::fabs(ls - 82.0) < 0.15, b);
        std::snprintf(b, sizeof b, "Leq(m): 1 kHz at -20 dBFS on C alone reads %.2f dB (want 79.4: M is -5.6 dB)", c1k);
        check(std::fabs(c1k - 79.41) < 0.15, b);
    }

    // ---- momentary, short-term and their maxima in Leq(m) (2026-12-25), on the test mix: 1 kHz on both sides reads
    // the sine's level + 3 dB (two channels) - 5.6 dB (M) + 105 dB (the scale), so -23 dBFS is 79.4 dB, -8 is 94.4 dB
    {
        const auto near = [](double v, double want) {
            return std::fabs(v - want) < 0.15;
        };
        const bn::ShownLoudness lufs = bn::shownLoudness(a, r128), leq = bn::shownLoudness(a, bn::kTargets[11]);
        check(lufs.whole == a.integrated && std::string(lufs.unit) == "LUFS", "R128 is shown in LUFS");
        check(leq.whole == a.leqm && leq.target == 85, "TASA is shown in Leq(m), against 85 dB");
        check(near(bn::LeqM::toDb(a.slotAt(300).shortTermLeqm), 79.42), "slot at 30 s: short-term Leq(m) 79.4 dB");
        check(near(leq.shortTermMax, 94.42),
              "max short-term Leq(m) " + bn::fixed1(leq.shortTermMax) + " dB (want 94.4)");
        // (the peak at 90 s fills half of its 400 ms: -0.5 dBFS less 3 dB)
        check(near(leq.momentaryMax, 98.93),
              "max momentary Leq(m) " + bn::fixed1(leq.momentaryMax) + " dB (want 98.9)");

        // the whole mix in columns adds up to the Leq(m) of the whole
        long long first = 0, last = 0;
        const auto columns = bn::mixColumns(a, bn::kTargets[11], 120, first, last);
        double power = 0;
        for (const auto& column : columns)
            power += std::pow(10, (column.level - bn::LeqM::kOffsetDb) / 10) / (double)columns.size();
        check(near(bn::LeqM::toDb(power), a.leqm), "the graph's columns average to the overall Leq(m)");

        // the graph's steps: the newest holds the end of the mix, -23 dBFS
        check(near(leq.step(a, (size_t)a.newestStep), 79.42), "the span graph's newest step reads 79.4 dB");

        bool loud = false;
        for (const auto& o : bn::findOutliers(a, bn::kTargets[11]))
            loud |= o.kind == bn::OutlierKind::loud && near(o.worst, 94.42);
        check(loud, "TASA: the loud passage is an outlier in Leq(m)");
    }

    // ---- the cinema targets: judged on Leq(m)
    {
        const bn::SpecResult tasa = bn::checkSpec(a, bn::kTargets[11]);
        check(!tasa.rows.empty() && tasa.rows[0].label == "Leq(m)", "TASA: the first row is Leq(m)");
        // 2026-12-25 (Bernd: cinema showed LUFS instead of Leq(m)): nothing in the check is in LUFS any more
        bool lufs = false;
        for (const auto& row : tasa.rows)
            lufs |= (row.want + row.got + row.diff).find("LU") != std::string::npos;
        check(!lufs, "TASA: no row in LUFS");
        std::printf("      the test mix: Leq(m) %.1f dB (TASA %s)\n", a.leqm, bn::lightName(tasa.rows[0].light));
        std::ofstream(dir + "/report-tasa.pdf", std::ios::binary) << bn::reportPdf(a, bn::kTargets[11], info);
    }

    std::printf("\n%s: %d failure(s)\n", failures ? "FAILED" : "passed", failures);
    return failures ? 1 : 0;
}
