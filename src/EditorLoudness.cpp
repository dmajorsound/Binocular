// =====================================================================================================================
//  Binocular - EditorLoudness.cpp
//
//  The loudness page, top to bottom (momentary, short-term and integrated are in the readings strip above it):
//    1. a slim bar: history span, target, measure mode, reset, report; on the right what to show (spec check, graph,
//       meters, 5.1 order) and the chevron that folds the bar away (then the numbers move up and the graph gets its
//       room)
//    2. the three numbers that complete a delivery check (true peak, loudness range, dialog), each with its verdict
//    3. the spec check (EditorSpecCheck.cpp), the history graph (time runs left to right, now at the right edge; the
//       whole mix: EditorWholeMix.cpp) and the meters; each can be hidden
//    4. one line for the rest: the maxima, timecode, measured time
//  2026-12-16 (Bernd's wish "key values always visible"): integrated, momentary and short-term moved from this page
//  into the strip, which is on every page; here they would only be shown twice.
// =====================================================================================================================

#include "PluginEditor.h"

#include "EditorText.h"
#include "Speakers.h"
#include "Timecode.h"

using bn::Canvas;
using bn::Theme;
using juce::String;

// ---- the parts of the page

// Where the meters sit and how large they are, in units of the window (scaled up when they have the page to
// themselves).
struct BinocularEditor::MeterLayout {
    // the loudness bars, left to right: I, M, S (I and S as chosen)
    static constexpr float kLiveWidth = 12, kBarGap = 16;
    // The integrated bar is 24 units wide, M and S 12 (2026-12-19, Bernd: "integrated a bit wider than momentary and
    // short-term", first 18, then "make it even wider"): the wider bar reads as the result of the whole measurement
    // and stands apart from the two live bars without a label. Rejected: a different shape or a frame (more visual
    // noise in a calm view).
    static constexpr float kIntegratedWidth = 24;

    bool withShortTerm, withIntegrated;
    int channels;
    float peakStep, peakWidth;  // from one peak meter to the next, and its width
    float loudnessWidth;        // all loudness bars with their gaps
    float left = 0, scale = 1;  // where the block begins (pixels) and how much it is enlarged

    MeterLayout(int channelCount, bool shortTerm, bool integrated)
        : withShortTerm(shortTerm), withIntegrated(integrated), channels(channelCount),
          // 7.1 (2026-12-16): eight meters, a little wider apart than 5.1's so the three-letter names (Lss, Lrs) fit
          peakStep(channelCount == 8   ? 15.0f
                   : channelCount == 6 ? 12.0f
                                       : 14.0f),
          peakWidth(channelCount >= 6 ? 7.0f : 9.0f) {
        const int live = shortTerm ? 2 : 1, gaps = live - (integrated ? 0 : 1);
        loudnessWidth = live * kLiveWidth + (integrated ? kIntegratedWidth : 0.0f) + gaps * kBarGap;
    }

    float peaksWidth() const { return (channels - 1) * peakStep + peakWidth; }

    float width() const { return loudnessWidth + 18 + peaksWidth() + 26; }  // bars, gap, peaks, scale
};

void BinocularEditor::drawLoudness(Canvas& c) {
    const float left = ux(26), right = ux(654) + wx * usc;
    drawLoudnessBar(c, left, right);
    const float numbersY = dTop + (controlsShown() ? 36 : 10);  // units; folded bar: the numbers move up
    drawDeliveryNumbers(c, left, right, numbersY);

    // ---- the content area: spec check, graph and meters
    const LoudnessScale scale = loudnessScale(uy(numbersY + 80), uy(428 + ex));  // time labels and the last line below
    const bool withGraph = proc.isOn(bn::pShowGraph), withMeters = proc.isOn(bn::pShowMeters);
    const bool withSpec = proc.isOn(bn::pShowSpec);

    // the spec check takes a column on the left (2026-12-16); graph and meters share what is left. A spec overlay on
    // the graph was rejected: it would hide the newest loudness, which is what one watches while mixing.
    float contentLeft = left;
    if (withSpec) {
        const float w = 196 * usc, top = scale.top - 8 * usc;
        drawSpecCheck(c, left, top, w, scale.bottom + 10 * usc - top);
        contentLeft = left + w + 22 * usc;
    }

    // the meters on the right of the graph; without a graph they get the whole width, with a scale of their own
    MeterLayout meters(an.channels, proc.isOn(bn::pMeterS), proc.isOn(bn::pMeterI));
    if (withGraph)
        meters.left = right - meters.width() * usc;
    else {
        const float room = right - contentLeft - 40 * usc, w = meters.width() * usc;
        meters.scale = juce::jmin(2.2f, room / w);
        meters.left = contentLeft + 40 * usc + (room - w * meters.scale) / 2;
    }

    const float graphLeft = contentLeft + 34 * usc;
    const float graphWidth = (withMeters ? meters.left - 18 * usc : right) - graphLeft;
    if (withGraph || withMeters)
        drawLoudnessScale(c, scale, withGraph ? graphLeft : meters.left - 8 * usc, withGraph ? graphWidth : 0);
    if (withGraph) {
        drawGraphGround(c, scale, graphLeft, graphWidth);
        if (proc.isOn(bn::pWholeMix))
            drawWholeMix(c, scale, graphLeft, graphWidth);  // the whole mix with its outliers (2026-12-16)
        else
            drawHistory(c, scale, graphLeft, graphWidth);
    }
    if (withMeters) {
        drawLoudnessMeters(c, scale, meters);
        drawPeakMeters(c, scale, meters);
    }
    if (!withGraph && !withMeters) {
        c.colour(th.dim);
        c.textC(fonts.note,
                withSpec ? "Graph and meters are hidden."
                         : "Graph and meters are hidden. Switch them on in the bar above.",
                (contentLeft + right) / 2, (scale.top + scale.bottom) / 2);
    }

    drawLoudnessLine(c, left, right);
}

// =====================================================================================================================
//  Bar and numbers
// =====================================================================================================================

// The bar on top (folded away: only the chevron stays, at the same place).
void BinocularEditor::drawLoudnessBar(Canvas& c, float left, float right) {
    const float y = uy(dTop + 10), h = 18 * usc;
    controlsToggle(c, right - 8 * usc, y + h / 2);
    if (!controlsShown())
        return;

    // ---- left: what is measured. Each part moves x on by its width and a gap of 6.
    float x = left;
    const auto list = [&](List which, int id, float w, const String& text) {
        dropdown(c, which, id, x, y, w * usc, h, text, fonts.note);
        x += (w + 6) * usc;
    };
    const auto action = [&](int id, float w, const char* text) {
        button(c, id, x, y, w * usc, h, false, text);
        x += (w + 6) * usc;
    };
    // (the span box is 16 units wider than before 2026-12-16, so "Whole mix" fits next to its arrow)
    list(List::span, hSpan, 70, proc.isOn(bn::pWholeMix) ? "Whole mix" : kSpanNames[proc.choice(bn::pSpan)]);
    list(List::target, hTarget, 128, target().name);
    list(List::measure, hMeasure, 70, kMeasureNames[proc.choice(bn::pMeasure)]);
    action(hLoudReset, 46, "Reset");
    // the loudness report (2026-12-16): next to Reset, because both act on the measurement as a whole
    action(hReport, 52, "Report");

    // ---- right, from right to left: what to show, and in 5.1 / 7.1 the meter order (left of the chevron)
    x = right - 22 * usc;
    const auto toggle = [&](int id, float w, int parameter, const char* text) {
        x -= w * usc;
        button(c, id, x, y, w * usc, h, proc.isOn(parameter), text);
        x -= 4 * usc;
    };
    toggle(hShowMeters, 52, bn::pShowMeters, "Meters");
    toggle(hShowGraph, 50, bn::pShowGraph, "Graph");
    // the spec check (2026-12-16): a switch like Graph and Meters, so each part of the page can be hidden alike
    toggle(hShowSpec, 50, bn::pShowSpec, "Spec");
    if (an.channels >= 6 && proc.isOn(bn::pShowMeters)) {
        x -= 54 * usc;
        dropdown(c, List::meterOrder, hMeterOrder, x, y, 54 * usc, h, proc.isOn(bn::pMeterOrder) ? "Film" : "ITU",
                 fonts.note);
    }
}

// The three numbers that complete a delivery check, each with its verdict in one short line, a third of the width each
// (2026-12-16: integrated moved to the strip; these three got its large figures).
void BinocularEditor::drawDeliveryNumbers(Canvas& c, float left, float right, float top) {
    // the dialog's line: its verdict where the target judges the dialog, otherwise how much of the mix is dialog
    const bool dialogFound = shown.has(shown.dialog);
    String dialogNote = "--";
    if (an.measuredSlots > 0)
        dialogNote = !dialogFound       ? String("no dialog found yet")
                     : verdict.onDialog ? verdict.head + ", " + bn::signedDecimal(shown.dialog - shown.target) + " LU"
                                        : bn::whole(an.dialogShare * 100) + " % of the time";

    const struct {
        int id;
        const char* label;
        bool has;
        double value;
        const char* unit;
        juce::uint32 dot;
        String note;
    } numbers[3] = {
        {hReading0 + 5, "TRUE PEAK MAX", an.truePeakMax > 0, bn::peakToDb(an.truePeakMax), "dBTP",
         verdict.truePeak.colour, verdict.truePeak.note},
        {hReading0 + 4, "LOUDNESS RANGE", an.range >= 0, an.range, "LU", verdict.range.colour, verdict.range.note},
        {hReading0 + 3, "DIALOG", dialogFound, shown.dialog, shown.unit,
         !dialogFound       ? th.dim
         : verdict.onDialog ? verdict.loudness.colour
                            : th.muted,
         dialogNote},
    };

    const float y = uy(top), w = (right - left) / 3;
    for (int k = 0; k < 3; k++) {
        const auto& n = numbers[k];
        const float column = left + k * w, x = column + (k ? 14 * usc : 0);
        if (k) {
            c.colour(th.line);
            c.vline(column, y + 2 * usc, 54 * usc);
        }
        addHit(n.id, column, y, w, 58 * usc);
        c.colour(th.dim);
        c.textL(fonts.caps, n.label, x, y + 5 * usc);
        c.colour(n.has ? th.text : th.dim);
        largeReading(c, x, y + 26 * usc, n.has ? bn::oneDecimal(n.value) : String("--"), n.unit);
        c.colour(n.dot);
        c.disc(x + 3 * usc, y + 50 * usc, 2.6f * usc);
        c.colour(th.muted);
        c.textL(fonts.tiny, n.note, x + 10 * usc, y + 50 * usc);
    }
    c.colour(th.line);
    c.hline(left, uy(top + 64), right - left);
}

// =====================================================================================================================
//  Graph
// =====================================================================================================================

// The loudness scale of this frame: the chosen zoom, with the target at 80 % of the height. Cinema (2026-12-25): the
// limit at two thirds, because it holds for the average, so the loud moments of a trailer go well above it.
BinocularEditor::LoudnessScale BinocularEditor::loudnessScale(float top, float bottom) const {
    static constexpr double spans[5] = {12, 18, 24, 32, 48}, steps[5] = {2, 3, 5, 10, 10};  // LU, and between lines
    const int zoom = juce::jlimit(0, 4, proc.choice(bn::pLoudZoom));
    const double above = spans[zoom] * (shown.cinema ? 1.0 / 3 : 6.0 / 32);
    LoudnessScale s;
    s.top = top;
    s.bottom = bottom;
    s.target = shown.target;
    s.tolerance = target().tol;
    s.lowest = shown.target + above - spans[zoom];
    s.highest = shown.target + above;
    s.step = steps[zoom];
    return s;
}

// The numbers of the scale, right-aligned at x, with a grid across the graph (gridWidth 0: no graph, no grid).
void BinocularEditor::drawLoudnessScale(Canvas& c, const LoudnessScale& s, float x, float gridWidth) {
    for (double v = std::ceil((s.lowest + 0.01) / s.step) * s.step; v < s.highest - 0.05; v += s.step) {
        c.colour(th.grid);
        c.hline(x, s.y(v), gridWidth);
        if (std::fabs(v - s.target) > s.step * 0.25) {
            c.colour(th.dim);
            c.textR(fonts.axis, String((int)v), x - 6 * usc, s.y(v));
        }
    }
    c.colour(th.mint);
    c.textR(fonts.axis, String((int)s.target), x - 6 * usc, s.y(s.target));
    addHit(hLoudScale, x - 34 * usc, s.top, 34 * usc, s.height());
}

// a short line at the target (cinema: at the limit)
void BinocularEditor::drawTargetLine(Canvas& c, const LoudnessScale& s, float x, float w) {
    c.colour(th.mint);
    c.rect(x, s.y(s.target) - 0.7f * usc, w, juce::jmax(c.hair, 1.4f * usc));
}

// under both graph views: the tolerance as a band, three time lines, the target and the floor
void BinocularEditor::drawGraphGround(Canvas& c, const LoudnessScale& s, float x, float w) {
    if (s.tolerance > 0) {
        const float top = s.y(s.target + s.tolerance);
        c.colour(Theme::mix(th.panel, th.mint, th.dark ? 0.10 : 0.12));
        c.rect(x, top, w, juce::jmax(c.hair, s.y(s.target - s.tolerance) - top));
    }
    c.colour(th.grid);
    for (int k = 1; k < 4; k++)
        c.vline(x + w * k / 4, s.top, s.height());
    drawTargetLine(c, s, x, w);
    c.colour(th.line);
    c.hline(x, s.bottom, w);
}

// The loudness of each moment as a clean line in the color of that moment (mint on target, amber and red louder, blue
// quieter) over a soft fill, straight from step to step; a gap where nothing was measured. Then the loudness of the
// whole measurement as a faint line across.
void BinocularEditor::drawLoudnessCurve(Canvas& c, const LoudnessScale& s, float x, float w,
                                        const std::vector<double>& levels) {
    const int n = (int)levels.size();
    const float step = w / n;
    const auto has = [&](int k) {
        return k >= 0 && k < n && levels[(size_t)k] > bn::kNoReading;
    };
    float yBefore = 0, y = has(0) ? s.y(levels[0]) : 0;
    for (int k = 0; k < n; k++) {
        const float yNext = has(k + 1) ? s.y(levels[(size_t)k + 1]) : y;
        if (has(k)) {
            // from the middle to the step before, over this step, to the middle to the next
            const float yLeft = has(k - 1) ? (y + yBefore) / 2 : y, yRight = (y + yNext) / 2;
            const float x0 = x + k * step, xMid = x0 + step / 2, x1 = x0 + step;
            // the fill reaches a pixel over the next step, so no seams show between the steps
            const float x2 = k < n - 1 ? x1 + juce::jmax(c.hair, 0.3f * step) : x1;
            const float yOver =
                yRight + (yNext - yRight) * juce::jmin(1.0f, (x2 - x1) / juce::jmax(0.0001f, 0.5f * step));

            const juce::uint32 colour = loudnessColour(levels[(size_t)k]);
            c.colour(Theme::mix(th.panel, colour, th.dark ? 0.32 : 0.30));
            c.polygon({x0, s.bottom, x0, yLeft, xMid, y, x1, yRight, x2, yOver, x2, s.bottom});
            c.colour(colour);
            c.line(x0, yLeft, xMid, y, 1.6f * usc);
            c.line(xMid, y, x1, yRight, 1.6f * usc);
        }
        yBefore = y;
        y = yNext;
    }

    if (s.shows(shown.whole)) {
        c.colour(th.text, 0.55f);
        c.hline(x, s.y(shown.whole), w);
    }
}

// The color of one moment against the target, in the graph and in the strip. Cinema (2026-12-25): amber above the
// limit, because such a moment pulls the average up toward it, otherwise mint. Never red: the limit holds for the whole
// programme, not for a moment.
juce::uint32 BinocularEditor::loudnessColour(double level) const {
    if (!shown.cinema)
        return th.loudness(level, shown.target, target().tol);
    return !shown.has(level) ? th.dim : level > shown.target ? th.warn : th.mint;
}

// The span view: the history of the chosen span in 360 steps, the oldest on the left.
void BinocularEditor::drawHistory(Canvas& c, const LoudnessScale& s, float x, float w) {
    constexpr int n = bn::LoudnessReadings::kSteps;
    const int newest = an.newestStep;
    curve.resize((size_t)n);
    for (int k = 0; k < n; k++) {
        const auto step = (size_t)((newest + 1 + k) % n);
        curve[(size_t)k] = newest >= 0 ? shown.step(an, step) : bn::kNoReading;
    }
    drawLoudnessCurve(c, s, x, w, curve);

    const int span = proc.choice(bn::pSpan);
    c.colour(th.dim);
    c.textL(fonts.axis, String("-") + kSpanNames[span], x, s.bottom + 10 * usc);
    c.textR(fonts.axis, "now", x + w, s.bottom + 10 * usc);
    addHit(hHistory, x, s.top, w, s.height());

    // the mouse over the graph shows the time and the loudness of that step
    if (hover == hHistory && listOpen == List::none) {
        const int k = juce::jlimit(0, n - 1, (int)std::floor((mousePos.x - x) / (w / n)));
        const double secondsAgo = (n - 1 - k) * (bn::HistoryGraph::spanSlots(span) / (double)n) * 0.1;
        const int seconds = (int)std::floor(secondsAgo + 0.5);
        drawCrosshair(c, s, x, w, (k + 0.5f) * (w / n), 6, seconds == 0 ? String("now") : "-" + bn::duration(seconds),
                      curve[(size_t)k]);
    }
}

// A line at the pointer (at: from the graph's left edge) with a dot on the curve and a small box: when, and how loud.
void BinocularEditor::drawCrosshair(Canvas& c, const LoudnessScale& s, float x, float w, float at, float boxTop,
                                    const String& when, double level) {
    const float lineX = x + at;
    c.colour(th.text, 0.35f);
    c.vline(lineX, s.top, s.height());
    if (s.shows(level)) {
        c.colour(loudnessColour(level));
        c.disc(lineX, s.y(level), 3 * usc);
    }

    const bool has = level > bn::kNoReading;
    const String value = has ? bn::oneDecimal(level) + " " + shown.unit : String("--");
    const float boxW = juce::jmax(c.width(fonts.valueTiny, value), c.width(fonts.tiny, when)) + 14 * usc;
    float boxX = lineX + 8 * usc;
    if (boxX + boxW > x + w)
        boxX = lineX - 8 * usc - boxW;  // no room on the right
    const float boxY = s.top + boxTop * usc;
    c.card(boxX, boxY, boxW, 30 * usc, 6 * usc, th.panel2, th.line);
    c.colour(th.muted);
    c.textL(fonts.tiny, when, boxX + 7 * usc, boxY + 9 * usc);
    c.colour(has ? th.text : th.dim);
    c.textL(fonts.valueTiny, value, boxX + 7 * usc, boxY + 21 * usc);
}

// =====================================================================================================================
//  Meters
// =====================================================================================================================

// The loudness bars on the graph's scale: M always, S and I as chosen (2026-12-18, Bernd's wish "integrated also as a
// vertical bar, on by default; short-term optional"). Integrated as a bar shows at a glance how far the whole mix sits
// from the target line while M and S move around it. Rejected: an integrated line across the M and S bars (it hides
// under their tops exactly when they are on target, the moment one wants to compare).
void BinocularEditor::drawLoudnessMeters(Canvas& c, const LoudnessScale& s, const MeterLayout& m) {
    const float k = m.scale;
    c.colour(th.dim);
    c.textC(fonts.caps, shown.measure, m.left + m.loudnessWidth / 2 * usc * k, s.top - 8 * usc);

    float x = 0;  // units from the left edge of the block
    const auto bar = [&](int id, const char* name, float width, double level, juce::uint32 colour, bool live) {
        const float barX = m.left + x * usc * k, w = width * usc * k;
        meterTrack(c, barX, s.top, w, s.height(), 3 * usc);
        if (level > s.lowest) {
            c.colour(colour, live ? 1.0f : 0.5f);
            c.box(barX, s.y(level), w, s.bottom - s.y(level), 3 * usc);
        }
        drawTargetLine(c, s, barX - 1 * usc, w + 2 * usc);
        c.colour(th.dim);
        c.textC(fonts.meter, name, barX + w / 2, s.bottom + 10 * usc);
        addHit(id, barX - 3 * usc, s.top, w + 6 * usc, s.height());
        x += width + MeterLayout::kBarGap;
    };

    // I (if shown) on the left, then M, then S if shown. 2026-12-19 (Bernd: "put the integrated bar on the left"):
    // the result comes first, next to the graph's newest loudness; the live bars follow toward the peaks.
    // Before: M, S, I from left to right.
    // Integrated takes the verdict's color (dialog-gated targets judge the dialog, so it is neutral then) and stays at
    // full strength when the DAW stops: it is the result of the measurement, not a live value. Momentary violet,
    // short-term blue (2026-12-19, Bernd's wish, see Theme::barM). The neutral integrated bar was blue until then; it
    // is gray now so it does not look like the short-term bar.
    if (m.withIntegrated)
        bar(hBarI, shown.cinema ? "All" : "I", MeterLayout::kIntegratedWidth, shown.whole,
            verdict.onDialog ? th.muted : verdict.loudness.colour, true);
    bar(hReading0, "M", MeterLayout::kLiveWidth, shown.momentary, th.barM, measuringNow());
    if (m.withShortTerm)
        bar(hReading0 + 1, "S", MeterLayout::kLiveWidth, shown.shortTerm, th.barS, measuringNow());
}

// The true peak meters, one per channel, from 0 down to -60 dB: what came since the last frame, falling back 20 dB per
// second, the highest held for 2 seconds. The order on screen is ITU (the analyzer's order) or film (Speakers.h).
void BinocularEditor::drawPeakMeters(Canvas& c, const LoudnessScale& s, const MeterLayout& m) {
    const float k = m.scale, w = m.peakWidth * usc * k, step = m.peakStep * usc * k;
    const float left = m.left + (m.loudnessWidth + 18) * usc * k, width = (m.channels - 1) * step + w;
    const bn::SpeakerSet& speakers = bn::speakerSet(m.channels);
    const bool filmOrder = m.channels >= 6 && proc.isOn(bn::pMeterOrder);
    const int limit = target().peak;
    const auto y = [&](double db) {
        return s.bottom - s.height() * (float)juce::jmin(1.0, (db + 60) / 60);
    };

    c.colour(th.dim);
    c.textC(fonts.caps, m.channels >= 6 ? "PEAK dBTP" : "PEAK", left + width / 2, s.top - 8 * usc);

    for (int slot = 0; slot < m.channels; slot++) {
        const auto channel = (size_t)(filmOrder ? speakers.filmOrder[slot] : slot);
        bn::PeakMeter& meter = peakMeters[channel];
        const double peak = an.peaks[channel].exchange(0.0f);
        if (!paused())
            meter.feed(peak > 0.000001 ? bn::peakToDb(peak) : -120, frameDt);

        const float x = left + slot * step;
        meterTrack(c, x, s.top, w, s.height(), 3 * usc);
        if (meter.level() > -60) {
            c.colour(meter.level() > limit ? th.red : meter.level() > limit - 6 ? th.warn : th.mint);
            c.box(x, y(meter.level()), w, s.bottom - y(meter.level()), 3 * usc);
        }
        if (meter.hold() > -60) {
            c.colour(meter.hold() > limit ? th.red : th.text, 0.9f);
            c.rect(x, y(meter.hold()), w, juce::jmax(c.hair, 1.5f * usc));
        }
        c.colour(th.dim);
        c.textC(fonts.meter, speakers.names[channel], x + w / 2, s.bottom + 10 * usc);
        addHit(hPeaks, x - 1 * usc, s.top, w + 2 * usc, s.height());
    }

    c.colour(th.dim);
    for (int db : {0, -6, -12, -24, -36, -48})
        c.textL(fonts.meter, String(db), left + width + 6 * usc, s.bottom - s.height() * (db + 60) / 60.0f);
}

// =====================================================================================================================
//  The last line
// =====================================================================================================================

// The maxima on the left, timecode and measured time on the right. (Momentary and short-term themselves are in the
// readings strip since 2026-12-16.)
void BinocularEditor::drawLoudnessLine(Canvas& c, float left, float right) {
    const float y = uy(457 + ex), top = y - 7 * usc, h = 14 * usc;

    float x = left;
    const auto maximum = [&](int id, const char* label, double level) {
        const String value = shown.has(level) ? bn::oneDecimal(level) : String("--");
        const float labelW = c.width(fonts.tiny, String(label) + " ");
        const float w = labelW + c.width(fonts.valueTiny, value);
        addHit(id, x, top, w, h);
        c.colour(th.muted);
        c.textL(fonts.tiny, label, x, y);
        c.colour(th.text);
        c.textL(fonts.valueTiny, value, x + labelW, y);
        x += w + 14 * usc;
    };
    maximum(hMaxMomentary, "Max M", shown.momentaryMax);
    maximum(hMaxShort, "Max S", shown.shortTermMax);
    c.colour(th.dim);
    c.textL(fonts.tiny, shown.unit, x - 10 * usc, y);

    const String measured = bn::duration(an.measuredSlots / 10) + " measured";
    const float measuredW = c.width(fonts.tiny, measured);
    addHit(hReading0 + 6, right - measuredW, top, measuredW, h);
    c.colour(th.muted);
    c.textR(fonts.tiny, measured, right, y);

    const int fps = frameRate();
    const String code = bn::timecode(proc.position.load(), fps, startHour()),
                 label = String("TC ") + kFpsNames[fps] + " ";
    const float codeRight = right - measuredW - 16 * usc;
    const float w = c.width(fonts.valueTiny, code) + c.width(fonts.tiny, label);
    listBox(List::timecode) = {codeRight - w, top, w, h};
    addHit(hTimecode, codeRight - w, top, w, h);
    c.colour(hover == hTimecode || listOpen == List::timecode ? th.text : th.muted);
    c.textL(fonts.tiny, label, codeRight - w, y);
    c.colour(th.blue);
    c.textR(fonts.valueTiny, code, codeRight, y);
}
