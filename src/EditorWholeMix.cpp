// =====================================================================================================================
//  Binocular - EditorWholeMix.cpp
//
//  The history graph over everything measured, not only the chosen span (2026-12-16, Bernd's wish), with markers for
//  outliers: true peak over the limit, short-term over a spec's maximum, loud moments that stick out of the mix. The
//  rules behind the markers are in SpecCheck.cpp; this file only draws them.
// =====================================================================================================================

#include "PluginEditor.h"

#include "EditorText.h"
#include "Timecode.h"

using bn::Canvas;
using bn::OutlierKind;
using juce::String;

// a slot of the measurement as the user reads it: timecode in Timecode mode, otherwise the measured time
String BinocularEditor::slotText(long long slot) const {
    return bn::slotTime(slot, proc.choice(bn::pMeasure), frameRate(), startHour());
}

// The graph area in "Whole mix" view: everything measured, the start on the left, the newest on the right, in the look
// of the span view.
void BinocularEditor::drawWholeMix(Canvas& c, const LoudnessScale& s, float x, float w) {
    const int columns = juce::jlimit(16, 720, (int)(w / (1.5f * usc)));
    wholeMix.refresh(an, target(), columns, juce::Time::getMillisecondCounterHiRes());
    addHit(hHistory, x, s.top, w, s.height());
    if (wholeMix.levels.empty()) {
        c.colour(th.dim);
        c.textC(fonts.note, "The whole mix shows here once Binocular measures.", x + w / 2, s.top + s.height() / 2);
        return;
    }
    drawLoudnessCurve(c, s, x, w, wholeMix.levels);

    // the time axis: the first and the last measured moment
    c.colour(th.dim);
    c.textL(fonts.axis, slotText(wholeMix.firstSlot), x, s.bottom + 10 * usc);
    c.textR(fonts.axis, slotText(wholeMix.lastSlot + 1), x + w, s.bottom + 10 * usc);

    drawOutliers(c, s, x, w);

    // the mouse over the graph shows the time and the loudness of that column
    if (hover == hHistory && listOpen == List::none) {
        const int n = (int)wholeMix.levels.size();
        const int k = juce::jlimit(0, n - 1, (int)std::floor((mousePos.x - x) / (w / n)));
        const double slots = (double)(wholeMix.lastSlot - wholeMix.firstSlot + 1);
        const long long slot = wholeMix.firstSlot + (long long)std::floor((k + 0.5) * slots / n);
        // (the box sits lower than in the span view: the markers are above it)
        drawCrosshair(c, s, x, w, (k + 0.5f) * (w / n), 20, slotText(slot), wholeMix.levels[(size_t)k]);
    }
}

// The outlier markers at the top edge: true peak in the first row, the loudness outliers below it. They register after
// the graph, so they win under the pointer; the one under the pointer shades the run it marks.
void BinocularEditor::drawOutliers(Canvas& c, const LoudnessScale& s, float x, float w) {
    // red for true peak, coral for a spec's short-term maximum, amber for a loud moment
    const auto colour = [&](OutlierKind kind) {
        return kind == OutlierKind::truePeak ? th.red : kind == OutlierKind::shortTerm ? th.coral : th.warn;
    };
    const double slots = (double)(wholeMix.lastSlot - wholeMix.firstSlot + 1);
    const auto at = [&](long long slot) {
        return x + w * (float)((slot - wholeMix.firstSlot) / slots);
    };

    int id = hMarker0;
    for (const bn::Outlier& o : wholeMix.outliers) {
        const float left = at(o.firstSlot), y = s.top + 2 * usc + (o.kind == OutlierKind::truePeak ? 0 : 9 * usc);
        if (hover == id) {
            c.colour(colour(o.kind), 0.18f);
            c.rect(left, s.top, juce::jmax(c.hair, at(o.lastSlot + 1) - left), s.height());
        }
        c.colour(colour(o.kind));
        c.polygon({left - 4 * usc, y, left + 4 * usc, y, left, y + 6 * usc});
        addHit(id, left - 5 * usc, y - 1 * usc, 10 * usc, 8 * usc);
        id++;
    }
}

// the status line for the marker under the pointer: what it is, when, how long and how loud
String BinocularEditor::outlierText(const bn::Outlier& o) const {
    const bool peak = o.kind == OutlierKind::truePeak;
    const String kind = peak                               ? "True peak over the limit"
                        : o.kind == OutlierKind::shortTerm ? "Short-term over the maximum"
                                                           : "Loud moment";
    const long long end = o.lastSlot + 1;
    return kind + ": " + slotText(o.firstSlot) + " " + bn::enDash() + " " + slotText(end) + " (" +
           bn::oneDecimal((end - o.firstSlot) / 10.0) + " s), up to " + bn::fixed1(o.worst) +
           (peak ? String(" dBTP.") : String(" ") + shown.unit + ".") +
           (o.kind == OutlierKind::loud
                ? " More than " + String((int)bn::kLoudOutlierLu) +
                      (shown.cinema ? " dB above the overall Leq(m)." : " LU above the integrated loudness.")
                : String());
}
