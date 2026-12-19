// =====================================================================================================================
//  Binocular - SpecCheck.cpp
//
//  The spec check (target against measured, with a traffic light), the outliers of the whole mix and the whole mix in
//  columns. See SpecCheck.h for why these exist and what each rule means.
// =====================================================================================================================

#include "SpecCheck.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace bn {

namespace {

const char* const kPlusMinus = "\xc2\xb1";  // "±" in UTF-8

// energy (mean square, K-weighted and channel-weighted) to LUFS, as the analyzer does it
double lufs(double e) {
    return e > 0 ? -0.691 + 10 * std::log10(e) : -200;
}

double toDb(double linear) {
    return linear > 0 ? 20 * std::log10(linear) : -200;
}

// a signed value with one decimal and a unit: "+1.2 LU"
std::string signedLu(double v) {
    return (v >= 0 ? "+" : "") + fixed1(v) + " LU";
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

// A slot as the user reads it: in Timecode mode the slots are the DAW position, so they become timecode at the chosen
// rate and start hour (the same counting as the window's timecode, 29.97 drop frame included); otherwise they count
// the measured time, shown as h:mm:ss.
std::string slotTime(long long slot, int measureMode, int fps, int startHour) {
    char b[48];
    const double secs = slot / 10.0;
    if (measureMode == 2) {
        static const double rate[6] = {24000.0 / 1001, 24, 25, 30000.0 / 1001, 30000.0 / 1001, 30};
        static const int base[6] = {24, 24, 25, 30, 30, 30};
        fps = std::clamp(fps, 0, 5);
        const bool neg = secs < 0;
        long long f = (long long)std::floor(std::fabs(secs) * rate[fps] + 0.0001);
        if (fps == 3) {  // drop frame: frame numbers 0 and 1 are skipped every minute except every tenth
            const long long d = f / 17982, m = f % 17982;
            f += 18 * d + (m > 1 ? 2 * ((m - 2) / 1798) : 0);
        }
        const int bs = base[fps];
        const int hh = (int)(f / (3600LL * bs)) + (startHour == 1 ? 1 : startHour == 2 ? 10 : 0);
        std::snprintf(b, sizeof b, fps == 3 ? "%s%02d:%02d:%02d;%02d" : "%s%02d:%02d:%02d:%02d", neg ? "-" : "",
                      hh % 24, (int)(f / (60LL * bs) % 60), (int)(f / bs % 60), (int)(f % bs));
        return b;
    }
    const long long s = (long long)std::floor(std::max(0.0, secs));
    std::snprintf(b, sizeof b, "%lld:%02lld:%02lld", s / 3600, s / 60 % 60, s % 60);
    return b;
}

const char* lightName(Light l) {
    return l == Light::green ? "OK" : l == Light::amber ? "Check" : l == Light::red ? "Fail" : "--";
}

// ---------------------------------------------------------------------------------------------------------------------
//  The spec check
// ---------------------------------------------------------------------------------------------------------------------

// The rows, in the order a delivery is judged: programme loudness, true peak, the short-term maximum (only specs that
// set one), loudness range (advice, not for short-form), the dialog share (dialog-gated specs).
// The rules are the window's verdicts (PluginEditor.cpp, drawLoudness) written as rows; they were moved here, not
// changed: within the tolerance is green, outside red, except the music services, which turn a loud master down
// instead of rejecting it (amber). A dialog-gated spec with too little dialog found (under 10 %) judges the full mix
// and shows amber at best, because the value the spec asks for is not really known.
SpecResult checkSpec(const Analyzer& an, const Target& tg) {
    SpecResult res;
    const bool useDialog = tg.dialog && an.dialog > -70 && an.dialogShare >= 0.1;
    res.usesDialog = useDialog;

    // ---- cinema (2026-12-18, Bernd's wish for Leq(m) for trailers): judged on Leq(m) after ISO 21727, the LUFS value
    // is shown for information only (cinema has no LUFS spec)
    if (tg.leqMax != 0) {
        CheckRow r;
        r.label = "Leq(m)";
        r.want = "max " + fixed1(tg.leqMax) + " dB";
        if (an.leqm <= -100) {
            r.got = "--";
            r.note = "nothing measured yet";
        } else {
            r.got = fixed1(an.leqm) + " dB";
            r.diff = (an.leqm - tg.leqMax >= 0 ? "+" : "") + fixed1(an.leqm - tg.leqMax) + " dB";
            r.light = an.leqm > tg.leqMax ? Light::red : Light::green;
            r.note = an.leqm > tg.leqMax
                         ? "too loud for the cinema limit, turn down " + fixed1(an.leqm - tg.leqMax) + " dB"
                         : "under the cinema limit";
        }
        res.rows.push_back(r);
        CheckRow info;
        info.label = "Integrated";
        info.want = "info only";
        info.got = an.integrated > -70 ? fixed1(an.integrated) + " LUFS" : std::string("--");
        info.note = "cinema is judged in Leq(m), not in LUFS";
        res.rows.push_back(info);
    }

    // ---- programme loudness
    if (tg.leqMax == 0) {
        CheckRow r;
        const double v = useDialog ? an.dialog : an.integrated;
        r.label = tg.dialog ? (useDialog ? "Dialog-gated" : "Integrated (little dialog)") : "Integrated";
        r.want = fixed1(tg.lufs) + " LUFS " + kPlusMinus + tolText(tg.tol);
        if (v <= -70) {
            r.got = "--";
            r.note = "nothing measured yet";
        } else {
            const double dev = v - tg.lufs;
            r.got = fixed1(v) + " LUFS";
            r.diff = signedLu(dev);
            if (std::fabs(dev) <= tg.tol) {
                r.light = Light::green;
                r.note = "on target";
            } else if (tg.streaming) {
                r.light = Light::amber;
                r.note = dev > 0 ? std::string(tg.name) + " turns it down " + fixed1(dev) + " dB"
                                 : "under the target, may sound quiet";
            } else {
                r.light = Light::red;
                r.note = dev > 0 ? "too loud, turn down " + fixed1(dev) + " dB"
                                 : "too quiet, turn up " + fixed1(-dev) + " dB";
            }
            if (tg.dialog && !useDialog && r.light == Light::green) {
                r.light = Light::amber;
                r.note = "little dialog found, the full mix was judged";
            }
        }
        res.rows.push_back(r);
    }

    // ---- true peak
    {
        CheckRow r;
        r.label = "True peak max";
        // cinema (2026-12-18): no true-peak spec exists, 0 dBTP only marks full-scale overs; the note says so, the
        // target column stays short so it fits the PDF table
        r.want = "max " + fixed1(tg.peak) + " dBTP";
        if (an.truePeakMax <= 0.000001) {
            r.got = "--";
            r.note = "no signal yet";
        } else {
            const double tp = toDb(an.truePeakMax);
            r.got = fixed1(tp) + " dBTP";
            r.diff = (tp - tg.peak >= 0 ? "+" : "") + fixed1(tp - tg.peak) + " dB";
            r.light = tp > tg.peak ? Light::red : Light::green;
            r.note = tg.leqMax != 0 ? (tp > tg.peak ? "over full scale" : "no full-scale overs")
                     : tp > tg.peak ? "over the limit"
                                    : "under the limit";
        }
        res.rows.push_back(r);
    }

    // ---- short-term maximum (EBU R128 s1 and other specs that set one)
    if (tg.maxShort != 0) {
        CheckRow r;
        r.label = "Short-term max";
        r.want = "max " + fixed1(tg.maxShort) + " LUFS";
        if (an.shortTermMax <= -70) {
            r.got = "--";
            r.note = "needs 3 seconds";
        } else {
            r.got = fixed1(an.shortTermMax) + " LUFS";
            r.diff = signedLu(an.shortTermMax - tg.maxShort);
            r.light = an.shortTermMax > tg.maxShort ? Light::red : Light::green;
            r.note = an.shortTermMax > tg.maxShort ? "a moment is too loud" : "under the maximum";
        }
        res.rows.push_back(r);
    }

    // ---- loudness range: Binocular's own advice (15 LU, 20 LU for film), never a fail
    if (!tg.shortForm) {
        CheckRow r;
        const double wide = tg.film ? 20 : 15;
        r.label = "Loudness range";
        r.want = "max " + tolText(wide) + " LU (advice)";
        if (an.range < 0) {
            r.got = "--";
            r.note = "needs a few seconds";
        } else {
            r.got = fixed1(an.range) + " LU";
            r.light = an.range > wide ? Light::amber : Light::green;
            r.note = an.range > wide ? "wide, quiet parts may get lost" : "fine";
        }
        res.rows.push_back(r);
    }

    // ---- dialog share: how sure the dialog-gated value is
    if (tg.dialog) {
        CheckRow r;
        r.label = "Dialog found";
        r.want = "min 10 % of the time";
        if (an.measuredSlots <= 0) {
            r.got = "--";
            r.note = "nothing measured yet";
        } else {
            char b[16];
            std::snprintf(b, sizeof b, "%d %%", (int)std::floor(an.dialogShare * 100 + 0.5));
            r.got = b;
            r.light = an.dialogShare >= 0.1 ? Light::green : Light::amber;
            r.note = an.dialogShare >= 0.1 ? "enough to judge the dialog" : "too little to judge the dialog";
        }
        res.rows.push_back(r);
    }

    for (const auto& r : res.rows)
        res.overall = worse(res.overall, r.light);
    return res;
}

// ---------------------------------------------------------------------------------------------------------------------
//  Outliers
// ---------------------------------------------------------------------------------------------------------------------

// Every slot of the measured range is tested for each kind; a run of slots that pass becomes one outlier. A gap of up
// to 10 slots (1 s) inside a run is bridged, so one loud passage is one marker, not a dozen.
std::vector<Outlier> findOutliers(const Analyzer& an, const Target& tg, int* totalFound) {
    std::vector<Outlier> out;
    int total = 0;
    if (an.lastSlot < an.firstSlot) {
        if (totalFound)
            *totalFound = 0;
        return out;
    }
    const long long first = std::max(an.firstSlot, an.lastSlot - Analyzer::kSlots + 1), last = an.lastSlot;
    const bool hasIntegrated = an.integrated > -70;
    const double loudAbove = an.integrated + kLoudOutlierLu;

    // one pass per kind keeps the runs of different kinds apart (they may overlap in time)
    for (int kind = 0; kind < 3; kind++) {
        const OutlierKind k = (OutlierKind)kind;
        if (k == OutlierKind::shortTerm && tg.maxShort == 0)
            continue;
        if (k == OutlierKind::loud && !hasIntegrated)
            continue;
        bool open = false;
        Outlier cur{k, 0, 0, -200};
        long long lastHit = 0;
        for (long long s = first; s <= last + 11; s++) {
            double v = -200;
            bool hit = false;
            if (s <= last) {
                const auto r = an.slotAt(s);
                if (r.used) {
                    if (k == OutlierKind::truePeak) {
                        v = toDb(r.truePeak);
                        hit = v > tg.peak;
                    } else {
                        v = lufs(r.shortTerm);
                        hit = r.shortTerm > 0 && v > (k == OutlierKind::shortTerm ? tg.maxShort : loudAbove);
                    }
                }
            }
            if (hit) {
                if (!open) {
                    cur = {k, s, s, v};
                    open = true;
                }
                cur.lastSlot = s;
                cur.worst = std::max(cur.worst, v);
                lastHit = s;
            } else if (open && s - lastHit > 10) {
                total++;
                if ((int)out.size() < kMaxOutliers)
                    out.push_back(cur);
                open = false;
            }
        }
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

// Each column is the mean momentary energy of its slots (as the span graph does it with its steps) and the highest true
// peak in it. A mix shorter than the columns gets one slot per column at most, so a short measurement is not stretched
// into steps that were never measured.
std::vector<MixColumn> mixColumns(const Analyzer& an, int columns, long long& first, long long& last) {
    std::vector<MixColumn> cols;
    first = 0;
    last = -1;
    if (an.lastSlot < an.firstSlot || columns <= 0)
        return cols;
    first = std::max(an.firstSlot, an.lastSlot - Analyzer::kSlots + 1);
    last = an.lastSlot;
    const long long n = last - first + 1;
    const int nc = (int)std::min<long long>(columns, n);
    cols.resize((size_t)nc);
    std::vector<double> sum((size_t)nc, 0.0), cnt((size_t)nc, 0.0);
    for (long long s = first; s <= last; s++) {
        const auto r = an.slotAt(s);
        if (!r.used)
            continue;
        const size_t c = (size_t)((s - first) * nc / n);
        if (r.momentary > 0) {
            sum[c] += r.momentary;
            cnt[c] += 1;
        }
        cols[c].peakDb = std::max(cols[c].peakDb, toDb(r.truePeak));
    }
    for (size_t c = 0; c < (size_t)nc; c++)
        cols[c].lufs = cnt[c] > 0 ? lufs(sum[c] / cnt[c]) : -200;
    return cols;
}

}  // namespace bn
