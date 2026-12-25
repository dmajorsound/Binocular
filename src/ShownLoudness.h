// =====================================================================================================================
//  Binocular - ShownLoudness.h
//
//  The loudness in the measure of the chosen target: LUFS for broadcast, film and streaming, dB Leq(m) for cinema. The
//  strip, the loudness page, the spec check and the report read their numbers here.
//
//  Why (2026-12-25, Bernd: "with the trailer target Binocular shows LUFS instead of Leq(m) values, change that in the
//  plug-in"): until then a cinema target only added a Leq(m) row to the spec check, while the large numbers, the graph
//  and the meters stayed in LUFS, a measure no cinema delivery asks for. Choosing the measure here, once, keeps every
//  part of the window in the same one. Rejected: a switch "LUFS / Leq(m)" (the target already says it, and the two
//  could contradict each other), and both measures side by side (twice the numbers, and which one counts?).
// =====================================================================================================================

#pragma once

#include "LeqM.h"
#include "Readings.h"
#include "Targets.h"
#include "Timeline.h"

namespace bn {

// The quietest Leq(m) that counts as a reading, dB: -70 dBFS on the scale of LeqM.h, about where the gate of BS.1770
// lies for LUFS. Below it the window shows "--", as it does for LUFS (2026-12-25).
inline constexpr double kQuietestLeqm = LeqM::kOffsetDb + kAbsoluteGate;

struct ShownLoudness {
    bool cinema;            // in Leq(m)
    const char* unit;       // behind a number
    const char* measure;    // over the meters
    const char* wholeName;  // the value of the whole measurement
    double quietest;        // a reading at or below this counts as none
    double target;          // the target loudness; cinema: the limit
    double momentary, shortTerm, whole, dialog, momentaryMax, shortTermMax;

    bool has(double value) const { return value > quietest; }

    // one slot of the timeline, and the mean of a graph step
    double shortTermOf(const SlotReading& r) const {
        return cinema ? LeqM::toDb(r.shortTermLeqm) : energyToLufs(r.shortTerm);
    }

    double step(const LoudnessReadings& an, size_t k) const {
        const double count = an.stepCount[k];
        if (count <= 0)
            return kNoReading;
        return cinema ? LeqM::toDb(an.stepLeqm[k] / count) : energyToLufs(an.stepEnergy[k] / count);
    }
};

inline ShownLoudness shownLoudness(const LoudnessReadings& an, const Target& tg) {
    if (tg.cinema())
        return {true,
                "dB Leq(m)",
                "Leq(m)",
                "Overall",
                kQuietestLeqm,
                tg.leqMax,
                an.momentaryLeqm,
                an.shortTermLeqm,
                an.leqm,
                an.dialogLeqm,
                an.momentaryLeqmMax,
                an.shortTermLeqmMax};
    return {false,        "LUFS",       "LUFS",        "Integrated", kAbsoluteGate,   tg.lufs,
            an.momentary, an.shortTerm, an.integrated, an.dialog,    an.momentaryMax, an.shortTermMax};
}

}  // namespace bn
