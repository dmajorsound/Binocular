// =====================================================================================================================
//  Binocular - SpecCheck.cpp
//
//  The spec check (target against measured, with a traffic light), the outliers of the whole mix and the whole mix in
//  columns. See SpecCheck.h for why these exist and what each rule means.
// =====================================================================================================================

#include "SpecCheck.h"
#include "ShownLoudness.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace bn {

namespace {

const char* const kPlusMinus = "\xc2\xb1";  // "±" in UTF-8
const char* const kNothing = "--";          // no measured value yet

// a value with its sign, one decimal and a unit: "+1.2 LU"
std::string withSign(double v, const char* unit) {
    return (v >= 0 ? "+" : "") + fixed1(v) + unit;
}

// the tolerance as the specs write it: 0.2, 0.5, 1, 2
std::string tolText(double tol) {
    char b[16];
    std::snprintf(b, sizeof b, tol == std::floor(tol) ? "%.0f" : "%.1f", tol);
    return b;
}

// the worse of two lights (red over amber over green; none only when both are none)
Light worse(Light a, Light b) {
    return (int)a > (int)b ? a : b;
}

}  // namespace

// ---------------------------------------------------------------------------------------------------------------------
//  Text helpers
// ---------------------------------------------------------------------------------------------------------------------

// one decimal, and never "-0.0"
std::string fixed1(double v) {
    char b[32];
    double r = std::round(v * 10) / 10;
    if (r == 0)
        r = 0;  // -0.0 -> 0.0
    std::snprintf(b, sizeof b, "%.1f", r);
    return b;
}

const char* lightName(Light l) {
    return l == Light::green ? "OK" : l == Light::amber ? "Check" : l == Light::red ? "Fail" : kNothing;
}

// ---------------------------------------------------------------------------------------------------------------------
//  The spec check
// ---------------------------------------------------------------------------------------------------------------------
//
// One function per row. The rules are the window's verdict (Verdict.cpp) written as rows; they
// were moved here, not changed: within the tolerance is green, outside red, except the music services, which turn a
// loud master down instead of rejecting it (amber). A dialog-gated spec with too little dialog found (under 10 %)
// judges the full mix and shows amber at best, because the value the spec asks for is not really known.

namespace {

// a row that has no measured value yet, and why
CheckRow emptyRow(const char* label, const std::string& want, const char* note) {
    CheckRow r;
    r.label = label;
    r.want = want;
    r.got = kNothing;
    r.note = note;
    return r;
}

// Cinema (2026-12-18, Bernd's wish for Leq(m) for trailers): judged on Leq(m) after ISO 21727. Until 2026-12-25 a
// second row showed the integrated LUFS "for info"; it went with the change to Leq(m) throughout (Bernd's wish). The
// LUFS value is still in the report.
CheckRow leqmRow(const Analyzer& an, const Target& tg) {
    CheckRow r = emptyRow("Leq(m)", "max " + fixed1(tg.leqMax) + " dB", "nothing measured yet");
    if (an.leqm <= kQuietestLeqm)
        return r;
    const double over = an.leqm - tg.leqMax;
    r.got = fixed1(an.leqm) + " dB";
    r.diff = withSign(over, " dB");
    r.light = over > 0 ? Light::red : Light::green;
    r.note = over > 0 ? "too loud for the cinema limit, turn down " + fixed1(over) + " dB" : "under the cinema limit";
    return r;
}

// programme loudness: the full mix, or the dialog for a dialog-gated spec
CheckRow programmeRow(const Analyzer& an, const Target& tg) {
    const bool useDialog = tg.dialog && an.dialog > kAbsoluteGate && an.dialogShare >= kMinDialogShare;
    CheckRow r = emptyRow(useDialog   ? "Dialog-gated"
                          : tg.dialog ? "Integrated (little dialog)"
                                      : "Integrated",
                          fixed1(tg.lufs) + " LUFS " + kPlusMinus + tolText(tg.tol), "nothing measured yet");
    const double v = useDialog ? an.dialog : an.integrated;
    if (v <= kAbsoluteGate)
        return r;

    const double dev = v - tg.lufs;
    r.got = fixed1(v) + " LUFS";
    r.diff = withSign(dev, " LU");
    if (std::fabs(dev) <= tg.tol) {
        r.light = Light::green;
        r.note = "on target";
    } else if (tg.streaming) {
        r.light = Light::amber;
        r.note = dev > 0 ? std::string(tg.name) + " turns it down " + fixed1(dev) + " dB"
                         : "under the target, may sound quiet";
    } else {
        r.light = Light::red;
        r.note = dev > 0 ? "too loud, turn down " + fixed1(dev) + " dB" : "too quiet, turn up " + fixed1(-dev) + " dB";
    }
    if (tg.dialog && !useDialog && r.light == Light::green) {
        r.light = Light::amber;
        r.note = "little dialog found, the full mix was judged";
    }
    return r;
}

// Cinema (2026-12-18): no true-peak spec exists, 0 dBTP only marks full-scale overs; the note says so, the target
// column stays short so it fits the PDF table.
CheckRow truePeakRow(const Analyzer& an, const Target& tg) {
    CheckRow r = emptyRow("True peak max", "max " + fixed1(tg.peak) + " dBTP", "no signal yet");
    if (an.truePeakMax <= 0.000001)
        return r;
    const double tp = peakToDb(an.truePeakMax);
    const bool over = tp > tg.peak, cinema = tg.cinema();
    r.got = fixed1(tp) + " dBTP";
    r.diff = withSign(tp - tg.peak, " dB");
    r.light = over ? Light::red : Light::green;
    r.note = cinema ? (over ? "over full scale" : "no full-scale overs") : over ? "over the limit" : "under the limit";
    return r;
}

// short-term maximum (EBU R128 s1 and other specs that set one)
CheckRow shortTermRow(const Analyzer& an, const Target& tg) {
    CheckRow r = emptyRow("Short-term max", "max " + fixed1(tg.maxShort) + " LUFS", "needs 3 seconds");
    if (an.shortTermMax <= kAbsoluteGate)
        return r;
    const bool over = an.shortTermMax > tg.maxShort;
    r.got = fixed1(an.shortTermMax) + " LUFS";
    r.diff = withSign(an.shortTermMax - tg.maxShort, " LU");
    r.light = over ? Light::red : Light::green;
    r.note = over ? "a moment is too loud" : "under the maximum";
    return r;
}

// loudness range: Binocular's own advice (15 LU, 20 LU for film), never a fail
CheckRow rangeRow(const Analyzer& an, const Target& tg) {
    const double most = widestRange(tg);
    CheckRow r = emptyRow("Loudness range", "max " + tolText(most) + " LU (advice)", "needs a few seconds");
    if (an.range < 0)
        return r;
    const bool wide = an.range > most;
    r.got = fixed1(an.range) + " LU";
    r.light = wide ? Light::amber : Light::green;
    r.note = wide ? "wide, quiet parts may get lost" : "fine";
    return r;
}

// dialog share: how sure the dialog-gated value is
CheckRow dialogRow(const Analyzer& an) {
    CheckRow r = emptyRow("Dialog found", "min 10 % of the time", "nothing measured yet");
    if (an.measuredSlots <= 0)
        return r;
    const bool enough = an.dialogShare >= kMinDialogShare;
    r.got = std::to_string((int)std::floor(an.dialogShare * 100 + 0.5)) + " %";
    r.light = enough ? Light::green : Light::amber;
    r.note = enough ? "enough to judge the dialog" : "too little to judge the dialog";
    return r;
}

}  // namespace

// The rows, in the order a delivery is judged: programme loudness, true peak, the short-term maximum (only specs that
// set one), loudness range (advice, not for short-form), the dialog share (dialog-gated specs).
SpecResult checkSpec(const Analyzer& an, const Target& tg) {
    SpecResult res;
    res.rows.push_back(tg.cinema() ? leqmRow(an, tg) : programmeRow(an, tg));
    res.rows.push_back(truePeakRow(an, tg));
    if (tg.maxShort != 0)
        res.rows.push_back(shortTermRow(an, tg));
    if (!tg.shortForm)
        res.rows.push_back(rangeRow(an, tg));
    if (tg.dialog)
        res.rows.push_back(dialogRow(an));

    for (const auto& r : res.rows)
        res.overall = worse(res.overall, r.light);
    return res;
}

// ---------------------------------------------------------------------------------------------------------------------
//  Outliers
// ---------------------------------------------------------------------------------------------------------------------

namespace {

constexpr int kBridgedSlots = 10;  // a gap of up to 1 s inside a run is bridged

// Every slot of the measured range is tested; a run of slots over the limit becomes one outlier. Short gaps are
// bridged, so one loud passage is one marker, not a dozen. value: what a slot reads
// (kNoReading, far under any limit, when it was not measured).
template <class Value>
std::vector<Outlier> runsOver(const Analyzer& an, OutlierKind kind, double limit, Value value) {
    std::vector<Outlier> runs;
    for (long long s = an.firstKeptSlot(); s <= an.lastSlot; s++) {
        const auto r = an.slotAt(s);
        const double v = value(r);
        if (v <= limit)
            continue;
        if (runs.empty() || s - runs.back().lastSlot > kBridgedSlots + 1)
            runs.push_back({kind, s, s, v});
        runs.back().lastSlot = s;
        runs.back().worst = std::max(runs.back().worst, v);
    }
    return runs;
}

}  // namespace

std::vector<Outlier> findOutliers(const Analyzer& an, const Target& tg, int* totalFound) {
    const auto truePeak = [](const SlotReading& r) {
        return peakToDb(r.truePeak);
    };
    const ShownLoudness shown = shownLoudness(an, tg);
    const auto shortTerm = [&](const SlotReading& r) {
        return shown.shortTermOf(r);
    };

    // each kind on its own keeps the runs of different kinds apart (they may overlap in time)
    std::vector<Outlier> out;
    int total = 0;
    const auto take = [&](const std::vector<Outlier>& runs) {
        total += (int)runs.size();
        const size_t room = (size_t)kMaxOutliers - out.size();
        out.insert(out.end(), runs.begin(), runs.begin() + (std::ptrdiff_t)std::min(room, runs.size()));
    };
    if (an.hasSlots()) {
        take(runsOver(an, OutlierKind::truePeak, tg.peak, truePeak));
        if (tg.maxShort != 0)
            take(runsOver(an, OutlierKind::shortTerm, tg.maxShort, shortTerm));
        if (shown.has(shown.whole))
            take(runsOver(an, OutlierKind::loud, shown.whole + kLoudOutlierLu, shortTerm));
    }
    std::sort(out.begin(), out.end(), [](const Outlier& a, const Outlier& b) {
        return a.firstSlot != b.firstSlot ? a.firstSlot < b.firstSlot : (int)a.kind < (int)b.kind;
    });
    if (totalFound)
        *totalFound = total;
    return out;
}

// ---------------------------------------------------------------------------------------------------------------------
//  The whole mix in columns
// ---------------------------------------------------------------------------------------------------------------------

// Each column is the mean momentary energy of its slots (as the span graph does it with its steps; cinema: the Leq(m)
// of its slots) and the highest true peak in it. A mix shorter than the columns gets one slot per column at most, so a
// short measurement is not stretched into steps that were never measured.
std::vector<MixColumn> mixColumns(const Analyzer& an, const Target& tg, int columns, long long& first,
                                  long long& last) {
    first = 0;
    last = -1;
    if (!an.hasSlots() || columns <= 0)
        return {};
    first = an.firstKeptSlot();
    last = an.lastSlot;

    const ShownLoudness shown = shownLoudness(an, tg);
    const long long slots = last - first + 1;
    std::vector<MixColumn> cols((size_t)std::min<long long>(columns, slots));
    const long long n = (long long)cols.size();
    for (long long c = 0; c < n; c++) {
        // the slots of this column: those with (slot - first) * n / slots == c
        const long long from = first + (c * slots + n - 1) / n, to = first + ((c + 1) * slots + n - 1) / n;
        double energy = 0, blocks = 0, peak = 0;
        for (long long s = from; s < to; s++) {
            const auto r = an.slotAt(s);
            const double power = tg.cinema() ? r.leqm : r.momentary;
            if (power > 0) {
                energy += power;
                blocks += 1;
            }
            peak = std::max(peak, (double)r.truePeak);
        }
        const double mean = blocks > 0 ? energy / blocks : 0,
                     level = tg.cinema() ? LeqM::toDb(mean) : energyToLufs(mean);
        if (shown.has(level))
            cols[(size_t)c].level = level;
        cols[(size_t)c].peakDb = peakToDb(peak);
    }
    return cols;
}

}  // namespace bn
