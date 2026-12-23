// =====================================================================================================================
//  Binocular - EditorControls.cpp
//
//  What sits between the display and the footer on the correlation, mono loss and goniometer pages: the total
//  correlation bar and the controls (knobs, offset, reference, hold), which can be folded to one slim row.
// =====================================================================================================================

#include "PluginEditor.h"

#include "EditorText.h"

using bn::Canvas;
using juce::String;

// The total: the full signal's correlation on one classic bar from -1 to +1, with its held low.
void BinocularEditor::drawTotal(Canvas& c) {
    const float y = uy(totalY), h = 10 * usc, x = ux(54), w = (562 + wx) * usc;
    c.colour(th.muted);
    c.textL(fonts.label, "Total", ux(16), y + h / 2);
    meterTrack(c, x, y, w, h, 5 * usc);

    const float mid = std::floor(x + w / 2);
    if (an.totalValid) {
        const double v = an.total;
        const float end = std::floor(x + w * (float)(v + 1) / 2);
        c.colour(th.correlation(v));
        if (v >= 0)
            c.box(mid, y, juce::jmax(h, end - mid + h / 2), h, 5 * usc);
        else
            c.box(juce::jmin(end - h / 2, mid - h), y, juce::jmax(h, mid - end + h / 2), h, 5 * usc);
        if (proc.isOn(bn::pHold) && an.totalHeld < v - 0.02) {
            c.colour(th.text, 0.85f);
            c.rect(x + w * (float)(an.totalHeld + 1) / 2, y - 2 * usc, juce::jmax(c.hair, 1.5f * usc), h + 4 * usc);
        }
    }
    c.colour(th.dim);
    c.vline(mid, y - 2 * usc, h + 4 * usc);
    c.colour(th.text);
    c.textR(fonts.valueSmall, an.totalValid ? bn::signedValue(an.total) : String("--"), ux(664) + wx * usc, y + h / 2);
    addHit(hTotal, ux(16), y - 4 * usc, fullWidth(), h + 8 * usc);
}

// The control strip under the display: knobs for bands and averaging, the offset readout, the reference curve and the
// hold switch.
// Folded (2026-12-16, Bernd's wish "a collapsible settings section"): one slim row that keeps the readings (time
// offset, polarity) and the chevron to open it again; the display takes the room. The chevron sits at the top right
// in both states, so it is always found in the same place (on the loudness page too).
void BinocularEditor::drawControls(Canvas& c) {
    const float y = uy(cTop), h = cH * usc;
    c.card(ux(16), y, fullWidth(), h, 10 * usc, th.panel, th.line);
    controlsToggle(c, ux(650) + wx * usc, controlsShown() ? uy(cTop + 13) : y + h / 2);
    if (controlsShown())
        drawOpenControls(c);
    else
        drawFoldedControls(c, y, h);
}

// folded: "Controls" to open it, then the offset and polarity in one line, on the right the hold state
void BinocularEditor::drawFoldedControls(Canvas& c, float y, float h) {
    const float mid = y + h / 2;
    const float titleW = c.width(fonts.label, "Controls");
    addHit(hControlsToggle, ux(16), y, titleW + 30 * usc, h);
    c.colour(hover == hControlsToggle ? th.text : th.muted);
    c.textL(fonts.label, "Controls", ux(30), mid);

    float x = ux(30) + titleW + 26 * usc;
    c.colour(th.line);
    c.vline(x - 13 * usc, mid - 6 * usc, 12 * usc);
    const String offset = "Offset " + (an.offsetFound ? bn::milliseconds(offsetMs()) : String("--"));
    const float offsetW = c.width(fonts.small, offset);
    addHit(hOffset, x, y, offsetW, h);
    c.colour(an.offsetFound ? th.text : th.dim);
    c.textL(fonts.small, offset, x, mid);
    x += offsetW + 16 * usc;

    if (an.offsetFound && an.polarity < 0)
        drawPolarityWarning(c, x, mid, c.width(fonts.label, "Polarity flipped") + 16 * usc);
    else if (an.offsetFound) {
        c.colour(th.mint);
        c.textL(fonts.small, "Polarity OK", x, mid);
    }

    static const char* const holds[3] = {"Hold lows off", "Hold lows 3 s", "Hold lows infinite"};
    c.colour(th.dim);
    c.textR(fonts.small, holds[juce::jlimit(0, 2, proc.choice(bn::pHold))], ux(632) + wx * usc, mid);
}

// Bands, Averaging, Offset, Reference, Hold. The goniometer page shows only what acts on it.
void BinocularEditor::drawOpenControls(Canvas& c) {
    const bool forBands = page() != Page::goniometer;
    const float wp = wx * usc;
    const float labelY = uy(cTop + 16), buttonY = uy(cTop + 41), buttonH = 22 * usc, noteY = uy(cTop + 88);

    // ---- the knobs
    if (forBands) {
        const bool sel = selectivityActive();
        const String value = sel ? "Sel. " + bn::whole(proc.get(bn::pSelectivity)) + " %"
                                 : String(bn::Analyzer::kBandCounts[juce::jlimit(0, 9, proc.choice(bn::pBands))]);
        knob(c, hBands, ux(80), knobFraction(sel ? hSelectivity : hBands), "Bands", value);
    }
    const double averaging = proc.get(bn::pAveraging);
    knob(c, hAveraging, ux(190) + std::floor(wp / 4), knobFraction(hAveraging), "Averaging",
         averaging < 1000 ? bn::whole(averaging) + " ms" : String(averaging / 1000, 1) + " s");

    drawOffset(c, ux(272) + std::floor(wp / 2), labelY, noteY);

    // ---- a label over a button
    const auto labelled = [&](const char* label, int id, float x, bool on, const char* text) {
        const float w = 80 * usc;
        c.colour(th.muted);
        c.textC(fonts.label, label, x + w / 2, labelY);
        button(c, id, x, buttonY, w, buttonH, on, text);
    };
    // reference: capture the current curve as a line, click again to clear it
    if (forBands)
        labelled("Reference", hReference, ux(466) + std::floor(wp * 3 / 4), reference.isOn(),
                 reference.isOn() ? "Clear" : "Capture");
    // hold lows: click: off / 3 s. Shift-click: infinite.
    static const char* const holds[3] = {"Off", "3 s", "Infinite"};
    const int hold = juce::jlimit(0, 2, proc.choice(bn::pHold));
    const float holdX = ux(572) + wp;
    labelled("Hold lows", hHold, holdX, hold > 0, holds[hold]);

    // reset: a quiet text button under Hold lows
    addHit(hResetPlugin, holdX, noteY - 9 * usc, 80 * usc, 18 * usc);
    c.colour(hover == hResetPlugin ? th.text : th.dim);
    c.textC(fonts.note, "Reset plugin", holdX + 80 * usc / 2, noteY);
}

// the time between the two sides and their polarity: info only, the audio is never moved
void BinocularEditor::drawOffset(Canvas& c, float x, float labelY, float noteY) {
    const float w = 140 * usc, y = uy(cTop + 30), h = 46 * usc, mid = x + w / 2;
    c.colour(th.muted);
    c.textC(fonts.label, "Offset", mid, labelY);
    meterTrack(c, x, y, w, h, 8 * usc);
    addHit(hOffset, x, y, w, h + 20 * usc);

    String value = "--", note = an.totalValid ? "no clear offset" : "no signal to compare";
    if (an.offsetFound) {
        // 5.1 and 7.1 (2026-12-16) are compared as their stereo downmix Lo / Ro
        const bool downmix = an.channels >= 6;
        const String late = an.offsetSamples < 0 ? (downmix ? "Ro" : "right") : (downmix ? "Lo" : "left");
        const int samples = (int)std::floor(std::fabs(an.offsetSamples) + 0.5);
        value = bn::milliseconds(offsetMs());
        note = bn::counted(samples, "sample", "samples") + " " + bn::middleDot() + " " +
               (samples == 0 ? String("in time") : late + " is late");
    }
    c.colour(an.offsetFound ? th.text : th.dim);
    c.textC(fonts.value, value, mid, y + 16 * usc);
    c.colour(th.muted);
    c.textC(fonts.note, note, mid, y + 35 * usc);

    if (an.offsetFound && an.polarity < 0)
        drawPolarityWarning(c, mid - 52 * usc, noteY, 104 * usc);
    else if (an.offsetFound) {
        c.colour(th.mint);
        c.textC(fonts.small, "Polarity OK", mid, noteY);
    }
}

// "Polarity flipped" as a red tag of width w, from x
void BinocularEditor::drawPolarityWarning(Canvas& c, float x, float cy, float w) {
    c.colour(th.red);
    c.box(x, cy - 8 * usc, w, 16 * usc, 8 * usc);
    c.colour(th.dark ? th.bg : 0xFFFFFFu);
    c.textC(fonts.label, "Polarity flipped", x + w / 2, cy);
}

// the time offset without its direction
double BinocularEditor::offsetMs() const {
    return std::fabs(an.offsetSamples) / an.sampleRate * 1000;
}

// The chevron that folds the controls away (pointing up) or opens them again (pointing down), at (cx, cy).
void BinocularEditor::controlsToggle(Canvas& c, float cx, float cy) {
    addHit(hControlsToggle, cx - 11 * usc, cy - 10 * usc, 22 * usc, 20 * usc);
    const bool hot = hover == hControlsToggle;
    if (hot) {
        c.colour(th.hover);
        c.disc(cx, cy, 9 * usc);
    }
    c.colour(hot ? th.text : th.muted);
    const float d = controlsShown() ? -1.0f : 1.0f;  // up or down
    c.line(cx - 4 * usc, cy - d * 2 * usc, cx, cy + d * 2 * usc, 1.5f * usc);
    c.line(cx, cy + d * 2 * usc, cx + 4 * usc, cy - d * 2 * usc, 1.5f * usc);
}

// =====================================================================================================================
//  Knob values
// =====================================================================================================================

// the parameter behind something one drags: the knobs and the manual downmix gains
int BinocularEditor::draggedParameter(int id) {
    switch (id) {
    case hBands:
        return bn::pBands;
    case hSelectivity:
        return bn::pSelectivity;
    case hAveraging:
        return bn::pAveraging;
    case hDmxCentre:
        return bn::pDmxCentre;
    case hDmxSurround:
        return bn::pDmxSurround;
    default:
        return bn::pDmxLfe;
    }
}

// Alt on the bands knob turns the selectivity instead
bool BinocularEditor::selectivityActive() const {
    return dragId == hSelectivity || (hover == hBands && altDown);
}

// where a knob stands on its track, 0 .. 1: bands in equal steps, selectivity linear, averaging logarithmic
// (10 ms .. 5 s)
double BinocularEditor::knobFraction(int id) const {
    const double v = proc.get(draggedParameter(id));
    return id == hBands ? v / 9 : id == hSelectivity ? v / 100 : std::log(juce::jmax(10.0, v) / 10) / std::log(500.0);
}

// the value of a knob at 0 .. 1 of its track
double BinocularEditor::knobValue(int id, double f) {
    f = juce::jlimit(0.0, 1.0, f);
    return id == hBands         ? std::floor(f * 9 + 0.5)
           : id == hSelectivity ? std::floor(f * 1000 + 0.5) / 10
                                : std::floor(10 * std::pow(500.0, f) + 0.5);
}
