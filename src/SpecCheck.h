// =====================================================================================================================
//  Binocular - SpecCheck.h
//
//  The measurement against a delivery spec: target and measured value side by side, with a traffic light per row
//  (green: meets the spec, amber: a warning or advice, red: outside the spec), the outliers of the whole mix, and the
//  whole mix reduced to a number of columns for a graph. Plain C++, no JUCE: the window, the report and the tests use
//  the same code.
//
//  Why (2026-12-16, Bernd's wish: "target profiles by click with a traffic light, target against measured", a loudness
//  history over the whole mix with markers for outliers, and a report): the loudness page showed the verdicts as
//  colored dots, but not the target next to the measured value, and nothing of the mix older than the chosen span.
//  The rules live here, once, so the window and the PDF never judge differently.
// =====================================================================================================================

#pragma once

#include <string>
#include <vector>
#include "Analyzer.h"
#include "Targets.h"
#include "Timecode.h"

namespace bn {

// the traffic light of one row (none: nothing measured yet)
enum class Light {
    none,
    green,
    amber,
    red
};

// one row of the spec check: what it is, what the spec wants, what was measured, the light and a short reason
struct CheckRow {
    std::string label;  // "Integrated", "True peak max" ...
    std::string want;   // the spec, e.g. "-23.0 LUFS \u00b10.5" (UTF-8)
    std::string got;    // the measured value with its unit, "--" when there is none
    std::string diff;   // the difference to the target, e.g. "+1.2 LU" (empty when it does not apply)
    Light light = Light::none;
    std::string note;  // one short line: why this light
};

// the full check of the current measurement against one target
struct SpecResult {
    std::vector<CheckRow> rows;
    Light overall = Light::none;  // the worst light of all rows
};

// The least share of dialog in a mix (0..1) for its dialog-gated loudness to count: under it, a dialog-gated spec is
// judged on the full mix. (2026-12-23: this limit stood in the window and in the spec check.)
inline constexpr double kMinDialogShare = 0.1;

// The widest loudness range (LU) that is still fine: beyond it, quiet parts may get lost. Advice, not a rule of a spec.
// (2026-12-23: this limit, too, stood in the window and in the spec check.)
inline double widestRange(const Target& tg) {
    return tg.film ? 20 : 15;
}

SpecResult checkSpec(const Analyzer& an, const Target& tg);

// ---- outliers of the whole mix
//
// Three kinds, each a run of 100 ms slots (gaps of up to 1 s are bridged, so one loud bang is one marker):
//   truePeak   the true peak of the slot is over the target's limit
//   shortTerm  the short-term loudness is over the target's maximum (only specs that set one, e.g. EBU R128 s1)
//   loud       the short-term loudness is more than kLoudOutlierLu above the integrated loudness of the mix: a moment
//              that sticks out of the mix as a whole. Cinema (2026-12-25): the same with Leq(m), in dB.
enum class OutlierKind {
    truePeak,
    shortTerm,
    loud
};

struct Outlier {
    OutlierKind kind;
    long long firstSlot, lastSlot;  // the run, in the analyzer's slots (100 ms each)
    double worst;                   // the highest value in the run: dBTP, or the measure of the target
};

// How far above the integrated loudness a short-term value must be to count as a loud outlier.
// 2026-12-16 (Bernd's wish for outlier markers): no spec defines a "loud outlier", so this is Binocular's own rule.
// 10 LU was chosen because a loudness range of up to 15-20 LU is normal for film (Binocular's own advice above), and
// the loud end of such a mix sits roughly 10 LU over the integrated value; anything beyond stands out. A fixed level
// above the target was rejected: a film judged at -27 dialog-gated has louder moments by design. To be checked with
// Bernd on real mixes.
inline constexpr double kLoudOutlierLu = 10;
inline constexpr int kMaxOutliers = 500;  // more would only fill the report; the count says how many were cut

std::vector<Outlier> findOutliers(const Analyzer& an, const Target& tg, int* totalFound = nullptr);

// ---- the whole mix in columns, for the graph (window and PDF)
struct MixColumn {
    double level = kNoReading;   // the column's loudness in the measure of the target (none: too quiet to count)
    double peakDb = kNoReading;  // the highest true peak in the column, dBTP
};

// the measured range split into `columns` columns; the slot range covered is returned in first / last
std::vector<MixColumn> mixColumns(const Analyzer& an, const Target& tg, int columns, long long& first, long long& last);

// ---- text helpers shared by the window and the report
std::string fixed1(double v);    // "-23.4", one decimal
const char* lightName(Light l);  // "OK", "Check", "Fail", "--"

}  // namespace bn
