// =====================================================================================================================
//  Binocular - Verdict.cpp
//
//  How the verdict is found and worded: the loudness against the target (broadcast, streaming and dialog-gated specs
//  each in their own words), then the true peak, then the loudness range.
// =====================================================================================================================

#include "Verdict.h"

#include "EditorText.h"
#include "ShownLoudness.h"
#include "SpecCheck.h"

using juce::String;

namespace bn {

namespace {

// the words for the loudness: "Too loud", "1.2 LU over -23, turn down 1.2 dB", and the color
struct Wording {
    String head, detail;
    juce::uint32 colour;
};

// "-23 ±0.5"
String targetWithTolerance(const Target& tg) {
    return whole(tg.lufs) + " " + plusMinus() + (tg.tol < 1 ? "0.5" : tg.tol < 1.5 ? "1" : "2");
}

// a dialog-gated spec: judged on the dialog, or on the full mix while there is little dialog
Wording judgeDialogSpec(double dev, bool onDialog, const Target& tg, const Theme& th) {
    const String lu = oneDecimal(std::fabs(dev)) + " LU";
    if (std::fabs(dev) <= tg.tol) {
        const String signedLu = String(dev >= 0 ? "+" : "-") + lu;
        return {"On target",
                onDialog ? "dialog " + signedLu + " from " + targetWithTolerance(tg)
                         : "full mix " + signedLu + ", little dialog",
                th.mint};
    }
    const bool loud = dev > 0;
    return {loud ? "Too loud" : "Too quiet",
            onDialog
                ? "dialog " + lu + (loud ? " over " : " under ") + whole(tg.lufs) + (loud ? ", turn down" : ", turn up")
                : "full mix " + lu + (loud ? " over" : " under") + ", little dialog",
            th.red};
}

// every other spec: broadcast rejects what is off target, a music service only turns loud masters down
Wording judgeFullMixSpec(double dev, const Target& tg, const Theme& th) {
    const String name = tg.name, target = whole(tg.lufs), lu = oneDecimal(std::fabs(dev));
    const bool loud = dev > 0;
    if (std::fabs(dev) <= tg.tol)
        return {"On target", signedDecimal(dev) + " LU from " + name + " (" + targetWithTolerance(tg) + ")", th.mint};
    if (tg.streaming)
        return loud ? Wording{"Turned down", name + " plays it " + lu + " dB quieter", th.warn}
                    : Wording{"Below target", lu + " LU under " + target + ", may sound quiet", th.blue};
    return loud ? Wording{"Too loud", lu + " LU over " + target + ", turn down " + lu + " dB", th.red}
                : Wording{"Too quiet", lu + " LU under " + target + ", turn up " + lu + " dB", th.red};
}

// Cinema: an upper limit, so everything up to it is fine, also far below (2026-12-25, Bernd's wish for Leq(m)
// throughout). Before, the strip said "Not judged" next to a judgement in the spec check. "Too quiet" was rejected: the
// limits of TASA and SAWA name no lowest level.
Wording judgeCinema(double leqm, double dev, const Target& tg, const Theme& th) {
    const String db = oneDecimal(std::fabs(dev)) + " dB", limit = "the limit of " + whole(tg.leqMax) + " dB";
    const String reads = "Leq(m) " + oneDecimal(leqm) + " dB, " + db;
    if (dev > 0)
        return {"Too loud", reads + " over " + limit + ", turn down " + db, th.red};
    return {"Under limit", reads + " under " + limit, th.mint};
}

Verdict::Line judgeTruePeak(const Analyzer& an, const Target& tg, const Theme& th) {
    const double tp = peakToDb(an.truePeakMax);
    const String limit(tg.peak);
    if (an.truePeakMax <= 0.000001)
        return {"True peak: no signal yet.", an.truePeakMax > 0 ? "OK, limit " + limit : String("no signal yet"),
                th.dim};
    if (tp > tg.peak)
        return {"True peak too high: " + oneDecimal(tp) + " dBTP, " + tg.name + " allows " + limit + ".",
                "too high, limit " + limit, th.red};
    return {"True peak OK: " + oneDecimal(tp) + " dBTP, limit " + limit + ".", "OK, limit " + limit, th.mint};
}

Verdict::Line judgeRange(const Analyzer& an, const Target& tg, const Theme& th) {
    if (an.range < 0)
        return {"Loudness range: needs a few seconds.", "needs a few seconds", th.dim};
    const String lu = oneDecimal(an.range) + " LU, ";
    if (an.range > widestRange(tg))
        return {"Wide loudness range: " + lu + "quiet parts may get lost.", "wide, quiet parts may get lost", th.warn};
    const String word = an.range < 4   ? "very even"
                        : an.range < 8 ? "even"
                        : tg.film      ? "fine for film"
                                       : "natural dynamics";
    return {"Loudness range: " + lu + word + ".", word, th.mint};
}

}  // namespace

Verdict judge(const Analyzer& an, const Target& tg, const Theme& th, bool live, bool waitsForPlay) {
    Verdict v;
    // dialog-gated targets (Netflix, Prime Video, ATSC long-form) judge the dialog once enough of it is found
    v.onDialog = tg.dialog && an.dialog > kAbsoluteGate && an.dialogShare >= kMinDialogShare;
    const ShownLoudness shown = shownLoudness(an, tg);
    const double judged = v.onDialog ? shown.dialog : shown.whole;
    const double dev = judged - shown.target;

    Wording w;
    if (!shown.has(judged)) {
        w = {"Waiting for audio",
             live           ? "measuring ..."
             : waitsForPlay ? "starts when the DAW plays"
                            : "no signal yet",
             th.dim};
        v.distance = w.detail;
    } else {
        w = tg.cinema() ? judgeCinema(judged, dev, tg, th)
            : tg.dialog ? judgeDialogSpec(dev, v.onDialog, tg, th)
                        : judgeFullMixSpec(dev, tg, th);
        v.distance = (v.onDialog ? "dialog " : "") + signedDecimal(dev) + (tg.cinema() ? " dB" : " LU");
    }

    v.head = w.head;
    v.loudness = {w.head + ": " + w.detail + ".", {}, w.colour};
    v.truePeak = judgeTruePeak(an, tg, th);
    v.range = judgeRange(an, tg, th);
    return v;
}

}  // namespace bn
