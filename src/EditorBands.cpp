// =====================================================================================================================
//  Binocular - EditorBands.cpp
//
//  The two pages with one bar per frequency band: Correlation and Mono loss, with the held lows, the reference curve
//  and, on a 5.1 or 7.1 track, the row that chooses the downmix.
// =====================================================================================================================

#include "PluginEditor.h"

#include "EditorText.h"

using bn::Canvas;
using bn::Theme;
using juce::String;

// where a band value sits in the display
struct BinocularEditor::BandPlot {
    bool mono;  // mono loss (dB) or correlation (+1 .. -1)
    float left, top, width, height;
    float headroom;  // kept free on top for the range button and the downmix row
    double rangeDb;  // how deep the mono loss scale reaches

    // correlation runs from +1 at the top to -1 at the bottom, mono loss from 0 dB at the top down to the range
    float y(double v) const {
        return mono ? top + headroom + (height - headroom) * (float)juce::jlimit(0.0, 1.0, -v / rangeDb)
                    : top + headroom + (height - headroom) * (float)(1 - v) / 2;
    }
};

// Correlation and mono loss: one bar per band, colored by its correlation (mint in phase, coral / red out of phase,
// faded when the band is quiet). Held lows show as short lines, the hovered band is highlighted, an optional reference
// curve shows a captured earlier state. In 5.1 the downmix row sits on top.
void BinocularEditor::drawBands(Canvas& c) {
    static constexpr double ranges[3] = {24, 48, 96};
    const bool mono = page() == Page::monoLoss;
    const BandPlot plot{mono,
                        ux(46),
                        uy(dTop + 10),
                        (608 + wx) * usc,
                        (dH - 36) * usc,
                        mono || downmixShown() ? 26 * usc : 0,
                        ranges[juce::jlimit(0, 2, proc.choice(bn::pRange))]};

    drawBandScales(c, plot);
    drawHoveredBand(c, plot);
    if (an.bands <= 128)
        drawBandBars(c, plot);
    else
        drawBandColumns(c, plot);
    drawReference(c, plot);

    // range button, mono loss only: top right inside the display
    if (mono) {
        const String text = "Range " + String((int)plot.rangeDb) + " dB";
        const float w = c.width(fonts.small, text) + 20 * usc;
        button(c, hRange, plot.left + plot.width - w, plot.top, w, 20 * usc, false, text);
    }
    if (downmixShown())
        drawDownmix(c, plot.left, plot.top);
}

// the ground, the value scale on the left and the frequencies below
void BinocularEditor::drawBandScales(Canvas& c, const BandPlot& p) {
    // a faint red ground where the mono sum loses level: below 0 / below -3 dB
    const float redTop = p.y(p.mono ? -3 : 0);
    c.colour(th.red, th.dark ? 0.035f : 0.03f);
    c.rect(p.left, redTop, p.width, p.top + p.height - redTop);

    // five marks. Mono loss 24 dB: 0 -3 -6 -12 -24, 48 dB: 0 -6 -12 -24 -48, 96 dB: 0 -12 -24 -48 -96
    static const char* const correlations[5] = {"+1", "+0.5", "0", "-0.5", "-1"};
    for (int k = 0; k < 5; k++) {
        const double v = !p.mono ? 1 - k * 0.5 : k == 0 ? 0 : -(p.rangeDb / 8) * std::pow(2.0, k - 1);
        const bool strong = v == (p.mono ? -3 : 0);  // where the red ground begins
        const float y = p.y(v);
        c.colour(strong ? th.line : th.grid);
        c.hline(p.left, y, p.width);
        c.colour(th.dim);
        c.textR(fonts.axis, !p.mono ? String(correlations[k]) : k == 0 ? String("0 dB") : String((int)v), ux(40), y);
    }

    // frequencies, logarithmic
    const double octaves = std::log(an.highHz / an.lowHz);
    for (int f : {20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000}) {
        if (f > an.highHz * 1.001)
            continue;
        const float x = p.left + p.width * (float)(std::log(f / an.lowHz) / octaves);
        c.colour(th.grid);
        c.vline(x, p.top, p.height);
        c.colour(th.dim);
        c.textC(fonts.axis, f < 1000 ? String(f) : String(f / 1000) + "k", x, p.top + p.height + 12 * usc);
    }
}

// finds the band under the pointer (the status line reads its values) and lights its column
void BinocularEditor::drawHoveredBand(Canvas& c, const BandPlot& p) {
    hoverBand = -1;
    addHit(hBandsArea, p.left, p.top, p.width, p.height);
    if (hover != hBandsArea || !juce::Rectangle<float>(p.left, p.top, p.width, p.height).contains(mousePos))
        return;
    const float w = p.width / (float)juce::jmax(1, an.bands);
    hoverBand = juce::jlimit(0, an.bands - 1, (int)std::floor((mousePos.x - p.left) / w));
    c.colour(th.line, 0.5f);
    c.rect(p.left + hoverBand * w, p.top, w, p.height);
}

// one bar, from the zero line to its value, and the lowest reading held as a short line
void BinocularEditor::drawBandBar(Canvas& c, const BandPlot& p, float x, float w, float radius, const BandValue& b) {
    const float zero = p.y(0), y = p.y(b.value), h = juce::jmax(c.hair, std::fabs(y - zero));
    const double strength = juce::jlimit(0.3, 1.0, (b.level + 80) / 50);  // quiet bands fade into the panel
    c.colour(Theme::mix(th.panel, th.correlation(b.corr), strength));
    if (w > c.hair)
        c.box(x, juce::jmin(y, zero), w, h, h >= 2 * radius + 2 ? radius : 0);  // very short bars stay square
    else
        c.rect(x, juce::jmin(y, zero), w, h);  // one pixel wide

    if (proc.isOn(bn::pHold) && b.held < b.value - (p.mono ? 0.5 : 0.02)) {
        c.colour(th.text, 0.85f);
        c.rect(x, p.y(b.held), w, juce::jmax(c.hair, 1.5f * usc));
    }
}

// up to 128 bands: a bar for each
void BinocularEditor::drawBandBars(Canvas& c, const BandPlot& p) {
    const float step = p.width / (float)juce::jmax(1, an.bands);
    const float w = juce::jmax(1.0f, step >= 5 * usc ? step - 2 * usc : step * 0.72f);
    const float radius = w >= 4 * usc ? 1.5f * usc : 0;
    const auto& values = p.mono ? an.monoLoss : an.corr;
    const auto& held = p.mono ? an.monoHeld : an.corrHeld;
    for (int i = 0; i < an.bands; i++) {
        const auto b = (size_t)i;
        if (an.hasSignal[b])
            drawBandBar(c, p, p.left + (i + 0.5f) * step - w / 2, w, radius,
                        {values[b], held[b], an.level[b], an.corr[b]});
    }
}

// more bands than room for bars: one pixel column each, the worst band of a column is shown
void BinocularEditor::drawBandColumns(Canvas& c, const BandPlot& p) {
    const auto& values = p.mono ? an.monoLoss : an.corr;
    const auto& held = p.mono ? an.monoHeld : an.corrHeld;
    const int n = an.bands, columns = juce::jmax(1, (int)std::floor(p.width / c.hair));
    for (int k = 0; k < columns; k++) {
        const int first = (int)std::floor((double)k * n / columns);
        const int last = juce::jmax(first, (int)std::floor((double)(k + 1) * n / columns) - 1);

        constexpr double kNothing = 1000;  // above every value
        BandValue worst{kNothing, kNothing, bn::kNoReading, 0};
        for (int i = first; i <= last && i < n; i++) {
            const auto b = (size_t)i;
            if (!an.hasSignal[b])
                continue;
            const double lowest = juce::jmin(worst.held, held[b]);
            if (values[b] < worst.value)
                worst = {values[b], lowest, an.level[b], an.corr[b]};
            worst.held = lowest;
        }
        if (worst.value < kNothing)
            drawBandBar(c, p, p.left + k * c.hair, c.hair, 0, worst);
    }
}

// reference curve: a thin line through the band centers, broken where a band had no signal
void BinocularEditor::drawReference(Canvas& c, const BandPlot& p) {
    reference.dropIfOutdated(an);
    if (!reference.isOn())
        return;
    const float step = p.width / (float)juce::jmax(1, an.bands);
    const auto& values = p.mono ? reference.monoLoss : reference.corr;
    c.colour(th.text, 0.75f);
    juce::Point<float> last;
    bool joined = false;
    for (int i = 0; i < an.bands; i++) {
        if (!reference.valid[(size_t)i]) {
            joined = false;
            continue;
        }
        const juce::Point<float> at{p.left + (i + 0.5f) * step, p.y(values[(size_t)i])};
        if (joined)
            c.line(last.x, last.y, at.x, at.y, 2 * c.hair);
        last = at;
        joined = true;
    }
}

// =====================================================================================================================
//  Downmix
// =====================================================================================================================

// the 5.1 downmix row belongs to the correlation and mono loss pages of a 5.1 track
bool BinocularEditor::downmixShown() const {
    return proc.surround.load() && page() <= Page::monoLoss;
}

// The 5.1 downmix row: which downmix the band pages measure (ITU-R BS.775, Modern, Manual), with its formula, or for
// Manual three fields for the gains.
void BinocularEditor::drawDownmix(Canvas& c, float x, float y) {
    const int mode = juce::jlimit(0, 2, proc.choice(bn::pDownmix));
    const float h = 20 * usc;
    // 7.1 (2026-12-16): the same row; the analyzer first folds the four surrounds to Ls / Rs (each -3 dB), the note
    // below says so
    const bool seven = an.channels == 8;
    const String head = seven ? "7.1 measured as downmix" : "5.1 measured as downmix";
    c.colour(th.muted);
    c.textL(fonts.small, head, x, y + h / 2);

    const float listX = x + c.width(fonts.small, head) + 8 * usc, listW = 118 * usc;
    dropdown(c, List::downmix, hDownmix, listX, y, listW, h, kDownmixNames[mode], fonts.small);

    const float restX = listX + listW + 14 * usc;
    if (mode == 2) {
        drawDownmixGains(c, restX, y, h);
        return;
    }
    c.colour(th.dim);
    c.textL(fonts.note,
            String(mode == 0 ? "Lo = L + 0.707 C + 0.707 Ls, LFE not used"
                             : "Lo = L + 0.707 C + 0.707 Ls + 0.316 LFE  (C, Ls/Rs -3 dB, LFE -10 dB)") +
                (seven ? "   (Ls = 0.707 Lss + 0.707 Lrs)" : ""),
            restX, y + h / 2);
}

// the manual gains: a name and a field each (drag up and down, Shift for fine steps, double-click for the default)
void BinocularEditor::drawDownmixGains(Canvas& c, float x, float y, float h) {
    static constexpr struct {
        int id, parameter;
        const char* name;
    } fields[3] = {
        {hDmxCentre, bn::pDmxCentre, "C"}, {hDmxSurround, bn::pDmxSurround, "Ls/Rs"}, {hDmxLfe, bn::pDmxLfe, "LFE"}};

    const float w = 62 * usc;
    for (const auto& f : fields) {
        c.colour(th.muted);
        c.textL(fonts.small, f.name, x, y + h / 2);
        x += c.width(fonts.small, f.name) + 6 * usc;

        const bool hot = hover == f.id || dragId == f.id;
        addHit(f.id, x, y, w, h);
        c.card(x, y, w, h, 6 * usc, hot ? th.hover : th.panel2, hot ? th.blue : th.line);

        const double db = proc.get(f.parameter);
        const bool off = f.id == hDmxLfe && db <= -39.9;
        c.colour(th.text);
        c.textC(fonts.small, off ? String("off") : (db > 0 ? "+" : "") + bn::oneDecimal(db) + " dB", x + w / 2,
                y + h / 2);
        x += w + 12 * usc;
    }
}
